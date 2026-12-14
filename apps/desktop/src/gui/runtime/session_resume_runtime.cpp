#include <chrono>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

#include "localization.h"
#include "rd_log.h"
#include "runtime/gui_runtime.h"

namespace crossdesk {

namespace {
// Cùng hạn với lần Join đầu; khai báo riêng để mọi lần thử nối lại dùng một hằng.
constexpr uint32_t kResumeJoinTimeoutMs = 30000;

auto_resume::Link ToLink(MiniRtcConnectionStatus status) {
  using auto_resume::Link;
  switch (status) {
    case MiniRtcConnectionConnected: return Link::connected;
    case MiniRtcConnectionConnecting:
    case MiniRtcConnectionGathering: return Link::connecting;
    case MiniRtcConnectionDisconnected: return Link::disconnected;
    case MiniRtcConnectionClosed: return Link::closed;
    case MiniRtcConnectionIncorrectPassword: return Link::rejected;
    default: return Link::failed;
  }
}

const char* PhaseName(auto_resume::Phase phase) {
  switch (phase) {
    case auto_resume::Phase::idle: return "idle";
    case auto_resume::Phase::recovering: return "recovering";
    case auto_resume::Phase::gave_up: return "gave_up";
    case auto_resume::Phase::closed: return "closed";
  }
  return "unknown";
}
}  // namespace

bool GuiRuntime::ResumeEligible(const RemoteSession& props) const {
  // Chỉ dùng lại mật khẩu người dùng đã chọn ghi nhớ; mã mời và mật khẩu tạm không bao giờ.
  if (!props.remember_password_ || props.used_temporary_password_ ||
      props.remote_password_[0] == '\0' || props.lan_session_ || props.wall_managed_ ||
      props.remote_trust_rejected_ || !props.stream_window_open_ || !IdConnectionsAllowed())
    return false;
  // Người dùng xoá thiết bị khỏi danh sách gần đây hoặc sửa mật khẩu đã lưu sau khi phiên mở:
  // mật khẩu trong bộ nhớ không còn là thứ người dùng muốn ghi nhớ nữa.
  return props.history_store_ &&
         props.history_store_->RecordGeneration(props.remote_id_) == props.history_generation_ &&
         props.history_store_->PasswordRevision(props.remote_id_) ==
             props.history_password_revision_;
}

bool GuiRuntime::UpdateSessionResume(const std::shared_ptr<RemoteSession>& props) {
  if (!props || props->closing_ || props->lan_session_) return false;
  auto& resume = props->resume_;
  // Gợi ý phải vào trước trạng thái Closed mà nó giải thích; ConsumeLink lấy nó sau khi đọc
  // trạng thái để Closed vừa đọc không bỏ lại gợi ý ghi ngay trước nó.
  const auto on_hint = [&](int64_t at) { resume.OnResumeHint(at); };
  const auto on_change = [&](MiniRtcConnectionStatus status) {
    const auto before = resume.phase();
    resume.OnLink(ToLink(status), ResumeEligible(*props), auto_resume::NowMs());
    if (before != resume.phase()) {
      LOG_INFO("Session resume {} -> {} after status {}", PhaseName(before),
               PhaseName(resume.phase()), static_cast<int>(status));
      if (before == auto_resume::Phase::recovering &&
          resume.phase() == auto_resume::Phase::gave_up)
        GiveUpResume(props);
    }
  };
  const auto keep = [&] {
    return resume.phase() == auto_resume::Phase::recovering ||
           (resume.phase() == auto_resume::Phase::gave_up && resume.attempts() > 0);
  };
  // Cửa sổ ở lại: lần Closed đi kèm cờ đã được tracker xử lý, CloseDisconnectedSessions bỏ qua nó.
  return auto_resume::ConsumeLink(props->remote_close_pending_, props->connection_status_,
                                  props->resume_hint_at_, props->resume_seen_status_, on_hint,
                                  on_change, keep);
}

void GuiRuntime::TickSessionResumes() {
  std::vector<std::shared_ptr<RemoteSession>> sessions;
  {
    std::shared_lock lock(remote_sessions_mutex_);
    for (const auto& [_, props] : remote_sessions_)
      if (props && !props->closing_ && !props->lan_session_) sessions.push_back(props);
  }
  for (const auto& props : sessions) {
    UpdateSessionResume(props);
    auto& resume = props->resume_;
    const auto now = auto_resume::NowMs();
    if (props->resume_peer_close_.valid() &&
        props->resume_peer_close_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      bool closed = true;
      try {
        props->resume_peer_close_.get();
      } catch (const std::exception& error) {
        LOG_WARN("Session resume peer teardown failed: {}", error.what());
        closed = false;
      }
      props->resume_peer_close_ = {};
      if (resume.attempt_in_flight() && !props->peer_) {
        if (closed) ContinueResumeAttempt(props);
        else resume.OnAttemptFailed(false, now);
      }
    }
    switch (resume.Tick(now)) {
      case auto_resume::Action::start_attempt: StartResumeAttempt(props); break;
      case auto_resume::Action::give_up: GiveUpResume(props); break;
      case auto_resume::Action::none: break;
    }
  }
}

void GuiRuntime::ReleaseResumePeer(const std::shared_ptr<RemoteSession>& props) {
  if (props->polling_join_) {
    MiniRtcCancelTrackedJoin(props->peer_, props->join_attempt_);
    props->polling_join_ = false;
  }
  const auto old_events = props->peer_events_;
  if (old_events) {
    old_events->StopAccepting();
    if (wake_) wake_->OnTransportGone(old_events.get());
    transfers_.Cancel(old_events.get());
  }
  MiniRtcPeerPtr* peer = nullptr;
  {
    // Luồng âm thanh và clipboard giữ khoá chia sẻ khi dùng peer_.
    std::unique_lock lock(remote_sessions_mutex_);
    peer = std::exchange(props->peer_, nullptr);
  }
  // Giữ nguyên peer_events_: callback cũ đang chạy vẫn đọc nó sau khi nhả khoá. Handler mới
  // chỉ thay vào ở ContinueResumeAttempt, khi luồng dọn dẹp đã chờ hết callback và huỷ peer cũ.
  if (peer) props->resume_peer_close_ = QueueIdPeerClose(peer, old_events, props->remote_id_);
}

void GuiRuntime::StartResumeAttempt(const std::shared_ptr<RemoteSession>& props) {
  ReleaseResumePeer(props);
  props->connection_status_.store(MiniRtcConnectionConnecting);
  props->resume_seen_status_ = MiniRtcConnectionConnecting;
  LOG_INFO("Session resume attempt {} queued", props->resume_.attempts());
  // Peer cũ vẫn đang huỷ trên hàng đợi: TickSessionResumes tiếp tục khi nó xong.
  if (!props->resume_peer_close_.valid()) ContinueResumeAttempt(props);
}

void GuiRuntime::ContinueResumeAttempt(const std::shared_ptr<RemoteSession>& props) {
  const auto now = auto_resume::NowMs();
  PollIdPeerCloses();
  if (props->closing_ || !peer_ || !IdConnectionsAllowed() || FindIdPeerClose(props->remote_id_)) {
    props->resume_.OnAttemptFailed(false, now);
    return;
  }
  // Kiểm lại trước mỗi lần thử: người dùng có thể đã xoá mật khẩu trong lúc chờ.
  if (!ResumeEligible(*props)) {
    LOG_INFO("Session resume stopped: the saved password is no longer eligible");
    props->resume_.Revoke();
    GiveUpResume(props);
    return;
  }
  // Mật khẩu đã ghi nhớ nằm sẵn trong phiên; không đọc lại và không lưu thêm gì.
  if (!props->connection_auth_.Begin(props->remote_password_)) {
    props->resume_.OnAttemptFailed(false, now);
    return;
  }
  // Tới đây peer cũ đã huỷ xong nên không còn callback nào đọc handler cũ. Handler cũ đã
  // đóng cổng callback, nên peer mới cần handler mới.
  auto events = std::make_shared<PeerEventHandler>(*this);
  events->BindIdViewer(props->remote_id_);
  {
    std::unique_lock lock(remote_sessions_mutex_);
    props->peer_events_ = std::move(events);
  }
  auto* peer = CreateViewerPeer(*props);
  if (!peer) {
    LOG_WARN("Session resume could not create a peer");
    props->connection_auth_.Complete();
    props->resume_.OnAttemptFailed(false, now);
    return;
  }
  {
    std::unique_lock lock(remote_sessions_mutex_);
    props->peer_ = peer;
  }
  MiniRtcInit(peer);
  props->join_error_ = nullptr;
  props->join_handed_off_ = false;
  props->join_attempt_ = NextJoinAttempt();
  props->join_started_ = std::chrono::steady_clock::now();
  props->polling_join_ = true;
  props->rejoin_ = false;
  const std::string target = props->remote_id_ + "@" + props->remote_password_;
  if (MiniRtcStartTrackedJoin(peer, target.c_str(), props->join_attempt_,
                              kResumeJoinTimeoutMs) != 0) {
    props->polling_join_ = false;
    props->connection_auth_.Complete();
    props->resume_.OnAttemptFailed(false, now);
    return;
  }
  LOG_INFO("Session resume attempt {} started, join attempt={}", props->resume_.attempts(),
           props->join_attempt_);
  PollIdJoin(props);
}

bool GuiRuntime::ResumeJoinFinished(const std::shared_ptr<RemoteSession>& props,
                                    MiniRtcJoinProgress phase) {
  auto& resume = props->resume_;
  if (!resume.attempt_in_flight()) return false;
  // Negotiating: Join đã giao cho ICE, kết quả đến qua trạng thái kết nối.
  if (phase == MiniRtcJoinProgress::Negotiating) return false;
  // Host đổi mật khẩu hoặc chứng chỉ sai: thử lại cũng vô ích, và không hỏi lại mật khẩu.
  const bool rejected = phase == MiniRtcJoinProgress::CertificateError ||
      (phase == MiniRtcJoinProgress::Rejected && props->connection_auth_.Get().password_required);
  props->join_error_ = nullptr;
  props->connection_auth_.Complete();
  resume.OnAttemptFailed(rejected, auto_resume::NowMs());
  LOG_INFO("Session resume attempt {} ended without a session, join result={}",
           resume.attempts(), static_cast<int>(phase));
  if (resume.phase() == auto_resume::Phase::gave_up) GiveUpResume(props);
  return true;
}

void GuiRuntime::GiveUpResume(const std::shared_ptr<RemoteSession>& props) {
  if (props->resume_.attempts() == 0) return;
  ReleaseResumePeer(props);
  props->connection_auth_.Complete();
  props->connection_status_.store(MiniRtcConnectionFailed);
  props->resume_seen_status_ = MiniRtcConnectionFailed;
  LOG_INFO("Session resume gave up after {} attempts", props->resume_.attempts());
}

bool GuiRuntime::SendSessionResumeHints() {
  if (managed_host_frontend_ || !peer_ || IsLocalPeer(peer_)) return false;
  std::vector<std::string> targets;
  {
    std::shared_lock lock(connection_status_mutex_);
    for (const auto& [id, status] : connection_status_)
      if (status == MiniRtcConnectionConnected && id.rfind("lan/", 0) != 0 &&
          session_resume_controllers_.count(id))
        targets.push_back(id);
  }
  if (targets.empty()) return false;
  RemoteAction hint{};
  hint.type = ControlType::session_resume;
  const auto message = hint.to_json();
  size_t sent = 0;
  for (const auto& id : targets)
    if (SendControllerData(id, message.data(), message.size(), control_data_label_.c_str()) == 0)
      ++sent;
  LOG_INFO("Session resume hint sent to {} of {} controllers", sent, targets.size());
  return sent > 0;
}

std::optional<std::string> GuiRuntime::SessionResumeText(const RemoteSession& props,
                                                         int language) {
  const auto& resume = props.resume_;
  if (resume.phase() == auto_resume::Phase::recovering)
    return resume.Calm(auto_resume::NowMs()) ? localization::signal_reconnecting[language]
                                                : localization::session_resume_retrying[language];
  if (resume.phase() == auto_resume::Phase::gave_up && resume.attempts() > 0)
    return localization::session_resume_failed[language];
  return std::nullopt;
}

}  // namespace crossdesk
