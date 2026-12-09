#include "features/clipboard/clipboard_controller.h"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>

#include <cstring>
#include <shared_mutex>
#include <tuple>
#include <utility>

#include "features/clipboard/clipboard_log_limiter.h"
#include "features/clipboard/clipboard_sync_policy.h"
#include "rd_log.h"
#include "runtime/gui_runtime.h"
#include "runtime/peer_transport.h"
#include "web_clipboard_protocol.h"
#include "clipboard.h"

namespace crossdesk {
namespace {

bool ConnectedViewer(const gui_detail::RemoteSession& session) {
  return !session.closing_ && session.peer_ &&
         session.connection_status_ == MiniRtcConnectionStatus::MiniRtcConnectionConnected;
}

<<<<<<< origin/mcp
// Gửi tới đúng máy được điều khiển của phiên xem. MiniRtcSendReliableDataFrame
// phát cho mọi kết nối của peer và luôn trả 0, nên lỗi gửi clipboard trước đây
// không bao giờ hiện ra; truyền tệp và xác thực thiết bị đã gửi theo cách này.
int SendToViewer(const gui_detail::RemoteSession& session, const std::string& text) {
  const auto wire = session.peer_events_
                        ? session.peer_events_->WireId(session.remote_id_)
                        : session.remote_id_;
  return PeerSendReliableDataFrameToPeer(session.peer_, text.data(), text.size(),
                                         session.clipboard_label_.c_str(),
                                         wire.data(), wire.size());
=======
ClipboardController::LocalUpdate PendingLocalUpdate() {
#if defined(__linux__) && !defined(__OHOS__)
  // Consume X11 notifications before enabling a recipient. Other active
  // recipients still need to see copies made while this device was paused.
  SDL_PumpEvents();
  SDL_Event event;
  bool changed = false;
  while (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_EVENT_CLIPBOARD_UPDATE,
                        SDL_EVENT_CLIPBOARD_UPDATE) > 0)
    changed |= !event.clipboard.owner;
  if (changed) return ClipboardController::LocalUpdate::ExternalChange;
#endif
  return ClipboardController::LocalUpdate::Check;
>>>>>>> a427a022
}

} // namespace

struct ClipboardController::WebSession {
  std::weak_ptr<PeerEventHandler> events;
  web_clipboard::Assembler assembler;
  std::atomic<bool> ready{false};
};

ClipboardController::ClipboardController(GuiRuntime &owner) : owner_(owner) {}
ClipboardController::~ClipboardController() { Shutdown(); }

void ClipboardController::SetEventType(uint32_t event_type) {
  event_type_ = event_type;
}

uint32_t ClipboardController::event_type() const { return event_type_; }

void ClipboardController::Initialize(bool sync_enabled) {
  sampled_change_.reset();
  unsent_baseline_ = false;
  next_poll_ = {};
  last_text_.clear();
  deferred_local_session_.reset();
  deferred_send_failures_ = 0;
  known_change_ = 0;
#ifndef __OHOS__
  // Chỉ đọc số đếm, không đọc nội dung: clipboard có trước lúc khởi động không
  // được gửi khi cửa sổ stream nhận focus.
  known_change_ = Clipboard::ChangeCount();
#endif
  startup_change_ = known_change_;
  local_only_text_.reset();
  viewer_changes_.Clear();
  last_files_.clear();
  local_files_ = false;
  deferred_file_session_.reset();

  sync_generation_.store(sync_enabled ? ++next_sync_generation_ : 0);
  events_enabled_.store(true, std::memory_order_release);
}

void ClipboardController::SetSyncEnabled(bool enabled) {
  if (enabled == (sync_generation_.load() != 0)) return;
  sampled_change_.reset();
  last_text_.clear();
  last_files_.clear();
  local_files_ = false;
  deferred_local_session_.reset();
  deferred_file_session_.reset();
  if (enabled) {
    const auto update = PendingLocalUpdate();
    sync_generation_.store(++next_sync_generation_);
    HandleLocalUpdate(update);
    return;
  }

  sync_generation_.store(0);
  ++clipboard_revision_;
  std::function<void(bool)> write;
  decltype(pending_reads_) reads;
  {
    std::lock_guard lock(pending_mutex_);
    pending_remote_text_.reset();
    pending_allowed_ = {};
    write.swap(pending_complete_);
    reads.swap(pending_reads_);
    pending_files_.reset();
  }
  if (write) write(false);
  for (auto& read : reads) read(std::nullopt);

  // Keep the negotiated channels, but finish outstanding requests and discard
  // partially assembled writes before the next generation starts.
  std::vector<std::tuple<std::string, std::shared_ptr<WebSession>, uint32_t>> interrupted;
  {
    std::lock_guard lock(web_sessions_mutex_);
    for (const auto& [remote, session] : web_sessions_) {
      if (const auto request = session->assembler.Cancel())
        interrupted.emplace_back(remote, session, request);
    }
  }
  for (const auto& [remote, session, request] : interrupted) {
    if (WebSessionActive(remote, session)) {
      const auto reply = web_clipboard::Frame(web_clipboard::kRejected, request);
      owner_.SendControllerData(remote, reply.data(), reply.size(), web_clipboard::kStream);
    }
  }
  RevokeFileOffers();
}

void ClipboardController::SetDeviceSyncEnabled(const std::string& device, bool enabled) {
  if (enabled) HandleLocalUpdate(PendingLocalUpdate());
  std::vector<std::string> revoke;
  {
    std::unique_lock lock(owner_.remote_sessions_mutex_);
    for (const auto& [id, session] : owner_.remote_sessions_) {
      if (session->device_preference_key_ != device) continue;
      session->clipboard_sync_enabled_ = enabled;
      if (!enabled) {
        ++session->input_generation_;
        if (deferred_local_session_.lock() == session) deferred_local_session_.reset();
        if (deferred_file_session_.lock() == session) deferred_file_session_.reset();
        revoke.push_back(id);
      }
    }
  }
  for (const auto& id : revoke) RevokeSessionFileOffers(id);
  if (enabled) HandleLocalUpdate();
}

void ClipboardController::Shutdown() {
  sync_generation_.store(0);
  events_enabled_.store(false, std::memory_order_release);
  StopFiles();
  deferred_local_session_.reset();
  {
    std::lock_guard lock(web_sessions_mutex_);
    web_sessions_.clear();
  }
  std::lock_guard<std::mutex> lock(pending_mutex_);
  pending_remote_text_.reset();
  pending_complete_ = {};
  pending_allowed_ = {};
  pending_reads_.clear();
}

bool ClipboardController::WebSessionActive(
    const std::string& remote_id, const std::shared_ptr<WebSession>& session) {
  if (!session || !events_enabled_.load(std::memory_order_acquire) ||
      !owner_.IsAuthorizedController(remote_id)) return false;
  const auto events = session->events.lock();
  if (!events || events != owner_.ControllerEvents(remote_id) ||
      !events->DataAllowed()) return false;
  std::lock_guard lock(web_sessions_mutex_);
  const auto found = web_sessions_.find(remote_id);
  return found != web_sessions_.end() && found->second == session;
}

void ClipboardController::ForgetWeb(const std::string& remote_id) {
  std::lock_guard lock(web_sessions_mutex_);
  web_sessions_.erase(remote_id);
}

void ClipboardController::ReceiveWeb(const char* data, size_t size,
                                      const std::string& remote_id,
                                      PeerEventHandler* source) {
  namespace clip = web_clipboard;
  if (!events_enabled_.load(std::memory_order_acquire) || owner_.unattended_host_ ||
      !owner_.IsAuthorizedController(remote_id) || !data ||
      size < clip::kHeaderBytes || size > clip::kHeaderBytes + clip::kChunkBytes)
    return;
  const auto events = owner_.ControllerEvents(remote_id);
  if (!events || events.get() != source || !events->DataAllowed()) return;
  const auto kind = clip::Read32(data), request = clip::Read32(data + 4);
  const bool hello = kind == clip::kHello && !request && size == clip::kHeaderBytes &&
                     clip::Read32(data + 8) == clip::kVersion && !clip::Read32(data + 12);
  std::shared_ptr<WebSession> session;
  std::string message;
  const auto generation = sync_generation_.load();
  {
    std::lock_guard lock(web_sessions_mutex_);
    if (!events_enabled_.load(std::memory_order_relaxed)) return;
    auto found = web_sessions_.find(remote_id);
    if (hello) {
      // A new application handshake also invalidates unfinished writes from
      // an earlier channel on the same controller connection.
      session = std::make_shared<WebSession>();
      session->events = events;
      web_sessions_[remote_id] = session;
    } else {
      if (found == web_sessions_.end() || found->second->events.lock() != events) return;
      session = found->second;
    }
    if (!hello && kind != clip::kRead && kind != clip::kClear) {
      if (!session->ready.load(std::memory_order_acquire) ||
          kind != clip::kText || !request) return;
      if (generation && generation == sync_generation_.load())
        message = session->assembler.Receive(std::string_view(data, size));
    }
  }
  if (hello) {
    if (!WebSessionActive(remote_id, session)) return;
    const auto ready = clip::Frame(clip::kReady, 0, clip::kVersion);
    if (owner_.SendControllerData(remote_id, ready.data(), ready.size(),
                                  clip::kStream) == 0)
      session->ready.store(true, std::memory_order_release);
    return;
  }
  if ((kind == clip::kRead || kind == clip::kClear) &&
      (!session->ready.load(std::memory_order_acquire) || !request ||
       size != clip::kHeaderBytes)) return;
  if (!generation || generation != sync_generation_.load()) {
    // One rejection per write even if it spans multiple transport frames.
    if ((kind != clip::kText || !clip::Read32(data + 12) || !message.empty()) &&
        WebSessionActive(remote_id, session)) {
      const auto rejected = clip::Frame(clip::kRejected, request);
      owner_.SendControllerData(remote_id, rejected.data(), rejected.size(), clip::kStream);
    }
    return;
  }
  if (kind == clip::kRead) {
    const auto send = [this, remote_id, session](const std::string& frame) {
      return WebSessionActive(remote_id, session) &&
          owner_.SendControllerData(remote_id, frame.data(), frame.size(), clip::kStream) == 0;
    };
    if (!QueueRead(generation, [send, request](std::optional<std::string> text) {
      if (!text) send(clip::Frame(clip::kRejected, request));
      else if (text->empty()) send(clip::Frame(clip::kEmpty, request));
      else if (!clip::SendText(*text, request, 16 * 1024, send))
        send(clip::Frame(clip::kRejected, request));
    })) send(clip::Frame(clip::kRejected, request));
    return;
  }
  if (kind == clip::kClear) message = clip::Frame(clip::kText, request);
  if (message.empty()) return;
  const std::weak_ptr<WebSession> weak = session;
  auto allowed = [this, remote_id, weak] {
    return WebSessionActive(remote_id, weak.lock());
  };
  auto complete = [this, remote_id, request, allowed](bool applied) {
    if (!allowed()) return;
    const auto ack = clip::Frame(applied ? clip::kApplied : clip::kRejected, request);
    owner_.SendControllerData(remote_id, ack.data(), ack.size(), clip::kStream);
  };
  message.erase(0, clip::kHeaderBytes);
  if (!TryQueueRemoteText(generation, std::move(message), {}, complete, std::move(allowed)))
    complete(false);
}

int ClipboardController::SendToController(const std::string& remote_id,
                                          const std::string& text) {
  std::shared_ptr<WebSession> session;
  {
    std::lock_guard lock(web_sessions_mutex_);
    const auto found = web_sessions_.find(remote_id);
    if (found != web_sessions_.end()) session = found->second;
  }
  if (!session) {
    const auto events = owner_.ControllerEvents(remote_id);
    return SendNativeText(remote_id, events.get(), text, [&](std::string_view packet) {
      return owner_.SendControllerData(remote_id, packet.data(), packet.size(),
                                       owner_.clipboard_label_.c_str());
    });
  }
  if (text.size() > web_clipboard::kMaxTextBytes) {
    ReportTextError(remote_id, text.size(), web_clipboard::kMaxTextBytes);
    return 0;
  }
  if (!session->ready.load(std::memory_order_acquire)) return 0;
  // Framing belongs to CrossDesk. Keep each complete packet within 16 KiB.
  return web_clipboard::SendText(text, 0, 16 * 1024,
      [this, &remote_id, &session](const std::string& frame) {
        return WebSessionActive(remote_id, session) &&
               owner_.SendControllerData(remote_id, frame.data(), frame.size(),
                                        web_clipboard::kStream) == 0;
      }) ? 0 : -1;
}

<<<<<<< origin/mcp
void ClipboardController::QueueRemoteText(const char* data, size_t size,
                                          const std::string& remote_id,
                                          std::function<void(bool)> complete,
                                          std::function<bool()> allowed) {
  if (!events_enabled_.load(std::memory_order_acquire)) {
    CLIPBOARD_LOG("Clipboard write dropped: clipboard events are disabled, {} bytes", size);
    return;
  }
  if (!data || (size == 0 && !complete)) {
    return;
  }
  if (size > kMaxClipboardTextBytes) {
    LOG_WARN("Ignore oversized remote clipboard text: {} bytes", size);
    return;
  }
  if (std::memchr(data, '\0', size) != nullptr) {
    LOG_WARN("Ignore remote clipboard text containing an embedded NUL byte");
    return;
  }
=======
void ClipboardController::ReceiveNativeText(const char* data, size_t size, const std::string& remote,
    PeerEventHandler& source, const std::shared_ptr<gui_detail::RemoteSession>& viewer) {
  const auto generation = sync_generation_.load();
  if (!generation || !data || (viewer && !viewer->CanSyncClipboard()) ||
      (!viewer && !owner_.IsAuthorizedController(remote))) return;
  const auto input = viewer ? viewer->input_generation_.load() : 0;
  auto value = source.ClipboardText().Receive(remote, {data, size}, generation, input);
  if (value.text.empty()) return;
  auto allowed = [this, remote, viewer, input, connection = value.connection] {
    return !connection.expired() && (viewer ? viewer->input_generation_.load() == input
                                            : owner_.IsAuthorizedController(remote));
  };
  TryQueueRemoteText(generation, std::move(value.text), viewer ? remote : std::string{},
                     {}, std::move(allowed));
}
>>>>>>> a427a022

bool ClipboardController::TryQueueRemoteText(uint64_t generation, std::string text,
                                             const std::string& remote_id,
                                             std::function<void(bool)> complete,
                                             std::function<bool()> allowed) {
  if (!generation || !events_enabled_.load() || (text.empty() && !complete)) return false;
  const auto session =
      remote_id.empty() ? nullptr : owner_.FindRemoteSession(remote_id);
<<<<<<< origin/mcp
  if (!remote_id.empty() && (!session || !session->clipboard_allowed_.load())) {
    CLIPBOARD_LOG("Clipboard write dropped: viewer session={} allowed={}, {} bytes",
                  session != nullptr, session && session->clipboard_allowed_.load(), size);
    return;
  }
  const auto generation = session ? session->input_generation_.load() : 0;
=======
  const auto input_generation = session ? session->input_generation_.load() : 0;
>>>>>>> a427a022
  std::function<void(bool)> superseded;
  {
    std::lock_guard<std::mutex> lock(pending_mutex_);
    if (generation != sync_generation_.load() || !events_enabled_.load() ||
        (!remote_id.empty() && (!session || !session->CanSyncClipboard() ||
                                input_generation != session->input_generation_.load()))) {
      return false;
    }
    // Only the newest clipboard value matters. Replacing it also bounds the
    // amount of memory a busy or malicious peer can queue.
    pending_remote_text_ = std::move(text);
    pending_remote_id_ = remote_id;
    pending_session_ = session;
    pending_generation_ = input_generation;
    superseded = std::move(pending_complete_);
    pending_complete_ = std::move(complete);
    pending_allowed_ = std::move(allowed);
  }
  if (superseded) superseded(false);

  SDL_Event event{};
  event.type = event_type_;
  if (event_type_ != 0 && !SDL_PushEvent(&event)) {
    // MainLoop also drains the pending value after its wait timeout.
    LOG_WARN("Failed to wake SDL loop for remote clipboard text: {}",
             SDL_GetError());
  }
  return true;
}

bool ClipboardController::QueueRead(uint64_t generation,
                                    std::function<void(std::optional<std::string>)> complete) {
  {
    std::lock_guard lock(pending_mutex_);
    if (generation != sync_generation_.load() || !events_enabled_.load() || pending_reads_.size() >= 32) return false;
    pending_reads_.push_back(std::move(complete));
  }
  SDL_Event event{};
  event.type = event_type_;
  if (event_type_) SDL_PushEvent(&event);
  return true;
}

void ClipboardController::ApplyPendingRemoteText() {
  if (!sync_generation_.load()) {
    return;
  }
  ApplyPendingWrite();
  ApplyPendingFiles();
  std::deque<std::function<void(std::optional<std::string>)>> reads;
  {
    std::lock_guard lock(pending_mutex_);
    reads.swap(pending_reads_);
  }
  if (!reads.empty()) {
    char* value = SDL_GetClipboardText();
    const std::optional<std::string> text = value ? std::optional<std::string>{value} : std::nullopt;
    SDL_free(value);
    for (auto& complete : reads) complete(text);
  }
}

void ClipboardController::ApplyPendingWrite() {
  std::optional<std::string> pending_text;
  std::string source_id;
  std::weak_ptr<gui_detail::RemoteSession> source_session;
  uint64_t generation = 0;
  std::function<void(bool)> complete;
  std::function<bool()> allowed;
  std::shared_ptr<gui_detail::RemoteSession> source;
  {
    std::lock_guard<std::mutex> lock(pending_mutex_);
    pending_text.swap(pending_remote_text_);
    source_id.swap(pending_remote_id_);
    source_session.swap(pending_session_);
    generation = pending_generation_;
    complete.swap(pending_complete_);
    allowed.swap(pending_allowed_);
  }
  if (!source_id.empty()) {
    auto props = owner_.FindRemoteSession(source_id);
    if (!props || props != source_session.lock() ||
        !props->CanSyncClipboard() ||
        props->input_generation_.load() != generation) {
      if (pending_text) {
        CLIPBOARD_LOG(
            "Clipboard write rejected: viewer session changed, current={} allowed={} "
            "generation_changed={}, {} bytes",
            props && props == source_session.lock(),
            props && props->clipboard_allowed_.load(),
            props && props->input_generation_.load() != generation, pending_text->size());
      }
      if (complete) complete(false);
      return;
    }
    source = std::move(props);
  }
  if (!pending_text) {
    if (complete) complete(false);
    return;
  }
  if (allowed && !allowed()) {
    CLIPBOARD_LOG("Clipboard write rejected: controller is not authorized, {} bytes",
                  pending_text->size());
    if (complete) complete(false);
    return;
  }

  // Always apply remote writes: the local OS clipboard may have changed since
  // the last poll, even when the received text still matches last_text_.
  const size_t bytes = pending_text->size();
  uint64_t change_before = 0;
#ifndef __OHOS__
  change_before = Clipboard::ChangeCount();
#endif
  const bool written = WriteLocalText(std::move(*pending_text));
  uint64_t change_after = 0;
#ifndef __OHOS__
  change_after = Clipboard::ChangeCount();
#endif
  // Số đếm thay đổi của hệ điều hành phải tăng sau khi ghi; không tăng nghĩa là
  // bản ghi không tới clipboard mà người dùng thấy khi dán. Nền tảng không có số
  // đếm này thì báo unknown.
  const char* advanced = !change_after ? "unknown"
                         : change_after != change_before ? "yes" : "no";
  CLIPBOARD_LOG("Clipboard applied: {} bytes, written={} change_advanced={}", bytes,
                written, advanced);
  // Máy gửi văn bản này đang giữ nó, nên không gửi ngược lại khi cửa sổ stream
  // của nó nhận focus; các phiên xem khác vẫn nhận văn bản này (RelayTextToViewers).
  if (written && source) HoldChange(*source, change_after);
  if (complete) complete(written);
}

bool ClipboardController::SetLocalTextWithoutSync(std::string text) {
  const size_t hash = ClipboardTextHash(text);
  if (!WriteLocalText(std::move(text))) return false;
  // Văn bản này (mật khẩu truy cập của Copy Password) không được gửi tiếp tới
  // phiên xem nào, kể cả phiên chưa giữ nó khi cửa sổ stream nhận focus.
  local_only_text_ = hash;
  return true;
}

bool ClipboardController::WriteLocalText(std::string text) {
  ClearFileOffer();
  if (!SDL_SetClipboardText(text.c_str())) {
    LOG_ERROR("Failed to write clipboard text: {}", SDL_GetError());
    return false;
  }

  // Record the write before SDL delivers its clipboard update event.
  last_text_ = std::move(text);
#ifndef __OHOS__
  // Nội dung này đến từ máy ở xa, nên không gửi ngược lại khi cửa sổ stream nhận
  // focus mà chưa có mốc lấy mẫu.
  known_change_ = Clipboard::ChangeCount();
#endif
  ++clipboard_revision_;
  last_files_.clear(); local_files_ = false;
  deferred_file_session_.reset();
  SendLocalFiles(true);
  deferred_local_session_.reset();
  return true;
}

bool ClipboardController::HasLocalRecipient() {
  {
    std::shared_lock lock(owner_.remote_sessions_mutex_);
    for (const auto& [_, session] : owner_.remote_sessions_) {
      if (!session || !session->clipboard_sync_enabled_ || !ConnectedViewer(*session)) continue;
      // A file offer can still be pasted after focus or control moves away.
      if (local_files_ || file_offer_ || session->clipboard_focused_) return true;
      if (session->stream_window_open_ && session->last_focused_stream_ &&
          session->control_mouse_) return true;
    }
  }
  for (const auto& id : owner_.ConnectedControllers())
    if (owner_.IsAuthorizedController(id)) return true;
  return false;
}

void ClipboardController::HandleLocalUpdate(LocalUpdate update) {
  if (!sync_generation_.load()) return;
  if (!HasLocalRecipient()) {
    if (sampled_change_) {
      CLIPBOARD_LOG("Clipboard sync paused: no eligible recipient");
      sampled_change_.reset();
      unsent_baseline_ = false;
      last_files_.clear();
      last_text_.clear();
      local_files_ = false;
      deferred_file_session_.reset();
      deferred_local_session_.reset();
      relay_pending_ = false;
      relay_failures_ = 0;
      SendLocalFiles(true);
    }
    next_poll_ = {};
    return;
  }

  const auto now = std::chrono::steady_clock::now();
  if (update == LocalUpdate::Poll && now < next_poll_) return;
  uint64_t change = 0;
#ifndef __OHOS__
  change = Clipboard::ChangeCount();
#endif
  // SDL notifications and focus changes bypass the fallback delay. Backends
  // without a sequence number only resample occasionally for missed events.
  const auto poll_interval = change ? std::chrono::milliseconds(250) : std::chrono::seconds(2);
  next_poll_ = now + poll_interval;
  const bool focus = update == LocalUpdate::StreamFocus || update == LocalUpdate::WallControl;
  if (change && sampled_change_ == change) {
    // Khi phiên nối lại, lần poll định kỳ thường lấy mẫu trước khi người dùng
    // bấm lại vào cửa sổ stream, nên bản sao chép làm trong lúc mất kết nối đã
    // bị ghi làm mốc. Lần nhận focus này lấy mẫu lại để gửi bù bản đó.
    if (!ResyncOnStreamFocus(unsent_baseline_, focus, change, known_change_)) {
      if (local_files_) {
        SendLocalFiles(false);
      } else {
        SendDeferredLocalText();
        // Phiên vừa nhận focus có thể chưa giữ văn bản hiện tại, ví dụ văn bản
        // vừa nhận từ một máy khác mà máy điều khiển này cũng đang nối tới.
        // Ngoài ra, lần gửi trước lỗi ở một phiên không có bản hoãn thì thử lại.
        if (focus) RelayTextToViewers(change, false);
        else if (relay_pending_) RelayTextToViewers(change, true);
      }
      return;
    }
    // Mốc chưa gửi tới ai nên không có tệp hay văn bản nào phải thu hồi.
    sampled_change_.reset();
    last_files_.clear();
    last_text_.clear();
  }
  // Bản sao chép làm trong khoảng không có người nhận vẫn tới phiên xem vừa nhận
  // focus, thay vì bị ghi làm mốc rồi không bao giờ được gửi.
  const bool stream_resync = ResyncOnStreamFocus(!sampled_change_, focus, change, known_change_);
  const bool baseline = !sampled_change_ && !stream_resync;
  // Nền tảng không có số đếm thay đổi (Linux) đọc lại clipboard mỗi 2 giây dù
  // không có gì đổi; chỉ ghi log khi biết chắc đây là một lần thay đổi thật.
  const bool log_sample = change != 0 || update != LocalUpdate::Poll || baseline;
#ifndef __OHOS__
  if (file_offer_) {
    if (Clipboard::OwnsFileOffer(file_offer_->offer)) {
      sampled_change_ = change;
      unsent_baseline_ = false;
      return;
    }
    ClearFileOffer();
    ++clipboard_revision_;
  }
  auto snapshot = Clipboard::GetFiles();
  if (!snapshot) return;
  auto files = std::move(*snapshot);
  if (!files.empty()) {
    oversized_text_bytes_ = 0;
    const bool changed = files != last_files_ || change != sampled_change_ ||
        (change == 0 && update == LocalUpdate::ExternalChange);
    // Điều khiển trên DeskHub wall chỉ gửi bù văn bản; tệp vẫn là mốc chưa gửi để
    // lần cửa sổ stream nhận focus mời nhận nó.
    const bool unsent =
        KeepFilesUnsent(baseline, stream_resync, update == LocalUpdate::WallControl);
    sampled_change_ = change;
    unsent_baseline_ = unsent;
    if (changed) {
      CLIPBOARD_LOG("Clipboard change: {} files, baseline={} focus_resync={}", files.size(),
                    unsent, stream_resync);
      if (!unsent) ++clipboard_revision_;
      last_files_ = std::move(files); last_text_.clear(); local_files_ = !unsent;
      deferred_local_session_.reset(); deferred_file_session_.reset();
    }
    if (!unsent) SendLocalFiles(changed, stream_resync);
    return;
  }
#endif
  if (!last_files_.empty()) {
    ++clipboard_revision_;
    last_files_.clear(); local_files_ = false; deferred_file_session_.reset();
    SendLocalFiles(true);
  }
  if (!SDL_HasClipboardText()) {
    oversized_text_bytes_ = 0;
    sampled_change_ = change;
    unsent_baseline_ = false;
    if (log_sample) CLIPBOARD_LOG("Clipboard change has no text, baseline={}", baseline);
    if (!last_text_.empty()) ++clipboard_revision_;
    last_text_.clear();
    deferred_local_session_.reset();
    return;
  }

  char *clipboard_text = SDL_GetClipboardText();
  if (!clipboard_text) {
    LOG_WARN("Failed to read local clipboard text: {}", SDL_GetError());
    return;
  }

  const size_t bytes = std::strlen(clipboard_text);
  const bool new_copy = change ? change != sampled_change_ : update == LocalUpdate::ExternalChange;
  sampled_change_ = change;
<<<<<<< origin/mcp
  unsent_baseline_ = baseline;
  if (text == last_text_) {
    if (log_sample) {
      CLIPBOARD_LOG("Clipboard change matches the last synchronized text: {} bytes, baseline={}",
                    text.size(), baseline);
    }
=======
  if (bytes > ClipboardTextChannels::kMaxTextBytes) {
    SDL_free(clipboard_text);
    if (!baseline && (new_copy || bytes != oversized_text_bytes_)) {
      ++clipboard_revision_;
      ReportTextError({}, bytes, ClipboardTextChannels::kMaxTextBytes);
    }
    oversized_text_bytes_ = bytes;
    last_text_.clear();
    deferred_local_session_.reset();
    return;
  }
  oversized_text_bytes_ = 0;
  std::string text(clipboard_text, bytes);
  SDL_free(clipboard_text);
  const bool retry = new_copy && text_notice_revision_ == clipboard_revision_.load();
  if (text == last_text_ && !retry) {
>>>>>>> a427a022
    SendDeferredLocalText();
    // Một lần sao chép mới ra đúng văn bản đã đồng bộ (hoặc cửa sổ stream vừa
    // nhận focus) vẫn phải tới phiên xem đang có quyền clipboard mà chưa giữ nó;
    // thiết bị đã giữ lần sao chép này, kể cả máy nguồn của nó, thì không nhận lại.
    // Nhánh này chỉ chạy với một số đếm mới (hoặc khi nhận focus), nên được đếm lại
    // số lần thử từ đầu: lần poll mà số đếm không đổi đã thoát ở nhánh
    // sampled_change_ == change phía trên và thử lại với retry, có giới hạn. Nền
    // tảng không có số đếm (change == 0) tới đây mỗi lần poll nhưng không gửi tiếp.
    if (!baseline || focus) RelayTextToViewers(change, false);
    return;
  }

  // Record the value before sending. Duplicate SDL notifications and a
  // remote write of the same value must not create a clipboard feedback loop.
  last_text_ = std::move(text);
  deferred_local_session_.reset();
  relay_pending_ = false;
  relay_failures_ = 0;
  if (baseline) {
    CLIPBOARD_LOG("Clipboard baseline recorded: {} bytes", last_text_.size());
    // Mốc chung chỉ cho biết văn bản này đã tới một máy nào đó hoặc đến từ máy ở
    // xa; phiên vừa nhận focus mà chưa giữ nó thì vẫn nhận.
    if (focus) RelayTextToViewers(change, false);
    return;
  }
  ++clipboard_revision_;
  if (last_text_.empty()) return;
<<<<<<< origin/mcp
  if (last_text_.size() > kMaxClipboardTextBytes) {
    LOG_WARN("Ignore oversized local clipboard text: {} bytes", last_text_.size());
    return;
  }
  // Mật khẩu của Copy Password không rời máy này, kể cả khi lần lấy mẫu này trông
  // như một lần sao chép mới: số đếm tăng thêm mà nội dung không đổi, sau khi văn
  // bản đã đồng bộ bị xoá lúc không còn người nhận.
  if (LocalOnlyText(local_only_text_, last_text_)) {
    CLIPBOARD_LOG("Clipboard holds local-only text, not sent: {} bytes", last_text_.size());
    return;
  }
=======
>>>>>>> a427a022

  // Lần gửi bù khi nhận focus chỉ dành cho phiên xem đang giữ focus; máy đang
  // điều khiển máy này vẫn chỉ nhận những thay đổi sau mốc của nó.
  if (stream_resync) CLIPBOARD_LOG("Clipboard resync on stream focus: {} bytes", last_text_.size());
  SendToPeers(last_text_, !stream_resync);
}

void ClipboardController::SendDeferredLocalText() {
  const auto session = deferred_local_session_.lock();
  if (!session) {
    return;
  }

  std::shared_lock lock(owner_.remote_sessions_mutex_);
  const auto current = owner_.remote_sessions_.find(session->remote_id_);
<<<<<<< origin/mcp
  const bool same = current != owner_.remote_sessions_.end() && current->second == session;
  if (!same || !ConnectedViewer(*session) ||
=======
  if (current == owner_.remote_sessions_.end() || current->second != session ||
      !ConnectedViewer(*session) || !session->clipboard_sync_enabled_ ||
>>>>>>> a427a022
      !session->stream_window_open_ || !session->last_focused_stream_ ||
      !session->control_mouse_) {
    CLIPBOARD_LOG("Clipboard deferred send dropped: {} bytes, current={} connected={} "
                  "window_open={} focused={} control={}",
                  last_text_.size(), same, ConnectedViewer(*session),
                  session->stream_window_open_.load(), session->last_focused_stream_.load(),
                  session->control_mouse_);
    deferred_local_session_.reset();
    return;
  }
<<<<<<< origin/mcp
  // Hàm này chạy mỗi 250ms khi cửa sổ stream chưa có focus, nên nhánh chờ này
  // không ghi log.
  if (!session->clipboard_allowed_.load()) {
    return;
  }

  // Lỗi gửi có thể chỉ là tạm thời (kênh dữ liệu chưa sẵn sàng ngay sau khi nối
  // lại), nên giữ bản hoãn để lần kiểm tra kế tiếp gửi lại. Số lần thử có giới
  // hạn để một kết nối đã hỏng không bị gửi mãi mỗi 250ms; chỉ cảnh báo ở lần
  // lỗi đầu và lần bỏ cuộc, các lần giữa đi qua bộ giới hạn log clipboard.
  const int ret = SendToViewer(*session, last_text_);
  if (ret != 0) {
    ++deferred_send_failures_;
    const bool retry = RetryDeferredSend(deferred_send_failures_);
    if (deferred_send_failures_ == 1 || !retry)
      LOG_WARN("Failed to send deferred clipboard data, ret={}, attempt={}", ret,
               deferred_send_failures_);
    CLIPBOARD_LOG("Clipboard deferred send failed: {} bytes, ret={} attempt={} retry={}",
                  last_text_.size(), ret, deferred_send_failures_, retry);
    if (!retry) {
      deferred_local_session_.reset();
      deferred_send_failures_ = 0;
    }
=======
  if (!session->clipboard_focused_) {
    return;
  }

  const int ret = SendToViewer(*session, last_text_);
  if (ret != 0) {
    ReportTextError(session->remote_id_, last_text_.size(), 0);
>>>>>>> a427a022
    return;
  }
  CLIPBOARD_LOG("Clipboard deferred send: {} bytes, attempts={}", last_text_.size(),
                deferred_send_failures_ + 1);
  HoldChange(*session, sampled_change_.value_or(0));
  deferred_local_session_.reset();
  deferred_send_failures_ = 0;
  RecordViewerSync();
}

<<<<<<< origin/mcp
void ClipboardController::RelayTextToViewers(uint64_t change, bool retry) {
  // Một lần gửi tiếp mới (nhận focus hoặc sao chép mới) đếm lại số lần thử từ đầu.
  if (!retry) relay_failures_ = 0;
  relay_pending_ = false;
  // Tệp và lời mời nhận tệp đi đường riêng (SendLocalFiles); ở đây chỉ gửi văn bản.
  // change == 0 (Linux) thì RelayTextToViewer không bao giờ cho gửi. Văn bản ghi
  // cục bộ không đồng bộ (mật khẩu của Copy Password) không bao giờ được gửi tiếp.
  if (change == 0 || last_text_.empty() || last_text_.size() > kMaxClipboardTextBytes ||
      local_files_ || !last_files_.empty() || file_offer_ ||
      LocalOnlyText(local_only_text_, last_text_)) {
    relay_failures_ = 0;
    return;
  }
  const auto deferred = deferred_local_session_.lock();
  size_t sent = 0, failed = 0;
  int result = 0;
  {
    std::shared_lock lock(owner_.remote_sessions_mutex_);
    for (const auto& [_, session] : owner_.remote_sessions_) {
      // Chỉ phiên đang có quyền clipboard (cửa sổ stream giữ focus, hoặc đang điều
      // khiển trên DeskHub wall); phiên nền nhận khi tới lượt nó được focus.
      if (!session || !ConnectedViewer(*session) || !session->clipboard_allowed_.load())
        continue;
      if (!RelayTextToViewer(change, startup_change_,
                             viewer_changes_.Held(session->DeviceRecordId())))
        continue;
      // Bản hoãn của phiên này đang chờ gửi lại đúng văn bản này.
      if (session == deferred) continue;
      const int ret = SendToViewer(*session, last_text_);
      if (ret == 0) {
        HoldChange(*session, change);
        ++sent;
        continue;
      }
      result = ret;
      ++failed;
    }
  }
  if (sent == 0 && failed == 0) {
    relay_failures_ = 0;
    return;
  }
  if (failed) {
    // Lỗi gửi có thể chỉ là tạm thời, mà các lần kiểm tra sau thấy clipboard không
    // đổi nên không tự gửi lại. Phiên lỗi chưa được ghi nhận là giữ văn bản, nên
    // các lần kiểm tra kế tiếp thử lại với cùng giới hạn số lần như bản hoãn. Khác
    // bản hoãn, cách này áp cả cho phiên điều khiển trên DeskHub wall, vốn không có
    // cửa sổ stream giữ focus.
    ++relay_failures_;
    relay_pending_ = RetryDeferredSend(relay_failures_);
    if (relay_failures_ == 1 || !relay_pending_)
      LOG_WARN("Failed to relay clipboard data, ret={}, attempt={}", result, relay_failures_);
  } else {
    RecordViewerSync();
  }
  CLIPBOARD_LOG("Clipboard relayed to viewers without it: {} bytes, sent={} failed={} ret={} "
                "attempt={} retry={}",
                last_text_.size(), sent, failed, result, relay_failures_, relay_pending_);
  if (!relay_pending_) relay_failures_ = 0;
}

void ClipboardController::NoteViewerCopy(const gui_detail::RemoteSession& session) {
  uint64_t change = 0;
#ifndef __OHOS__
  // Đọc số đếm từ luồng mạng: GetClipboardSequenceNumber không cần mở clipboard,
  // và luồng theo dõi clipboard trên macOS cũng đọc changeCount ngoài luồng chính.
  change = Clipboard::ChangeCount();
#endif
  // Bản máy kia tự sao chép mới hơn nội dung máy này có ở số đếm hiện tại, nên
  // ghi như thể nó đã giữ lần sao chép đó; lần sao chép sau đó vẫn tới nó.
  //
  // Bản này tới trễ sau lúc máy kia sao chép (chờ lần lấy mẫu của nó rồi qua
  // mạng), và gói tin không mang thông tin thứ tự. Một lần sao chép trên máy này
  // trong khoảng trễ đó có thể cũ hơn hoặc mới hơn bản kia mà không phân biệt được.
  // Khi đó giữ bản của máy kia: ghi đè nó làm mất thứ người dùng bên đó vừa sao
  // chép, còn lần sao chép trên máy này vẫn nằm ở đây và một lần sao chép mới vẫn
  // tới máy kia khi cửa sổ stream nhận focus.
  HoldChange(session, change);
}

void ClipboardController::HoldChange(const gui_detail::RemoteSession& session,
                                     uint64_t change) {
  viewer_changes_.Hold(session.DeviceRecordId(), change);
}

void ClipboardController::RecordViewerSync() {
  // Máy kia đã nhận văn bản của lần lấy mẫu hiện tại, nên lần nhận focus sau
  // một khoảng không có người nhận không gửi lại nó và ghi đè thứ người dùng
  // bên đó đã sao chép trong lúc ấy. Chỉ gọi sau khi gửi văn bản thành công.
  if (sampled_change_ && *sampled_change_) known_change_ = *sampled_change_;
}

int ClipboardController::SendToPeers(const std::string &text, bool include_controllers) {
  size_t viewers = 0, deferred = 0, skipped = 0, failed = 0, controllers = 0;
  int result = 0;
  // Văn bản gửi ở đây là của lần lấy mẫu hiện tại (HandleLocalUpdate).
  const uint64_t change = sampled_change_.value_or(0);
=======
int ClipboardController::SendNativeText(const std::string& remote, PeerEventHandler* events,
    const std::string& text, const std::function<int(std::string_view)>& send) {
  if (!events) return -1;
  using Result = ClipboardTextChannels::SendResult;
  const auto result = events->ClipboardText().Send(remote, text,
      [&](std::string_view packet) { return send(packet) == 0; });
  if (result == Result::PeerLimit) ReportTextError(remote, text.size(), kMaxClipboardBytes);
  if (result == Result::TooLarge) ReportTextError({}, text.size(), ClipboardTextChannels::kMaxTextBytes);
  return result == Result::Failed ? -1 : 0;
}

int ClipboardController::SendToViewer(const gui_detail::RemoteSession& viewer,
                                     const std::string& text) {
  return SendNativeText(viewer.remote_id_, viewer.peer_events_.get(), text,
      [&](std::string_view packet) {
        return MiniRtcSendReliableDataFrame(viewer.peer_, packet.data(), packet.size(),
                                            viewer.clipboard_label_.c_str());
      });
}

void ClipboardController::SendToPeers(const std::string& text) {
>>>>>>> a427a022
  std::shared_lock lock(owner_.remote_sessions_mutex_);
  for (const auto &[remote_id, props] : owner_.remote_sessions_) {
    if (!props || !props->clipboard_sync_enabled_ || !ConnectedViewer(*props)) {
      continue;
    }
    if (!props->clipboard_focused_) {
      // Copying in another local app temporarily releases keyboard control.
      // Keep this copy for the same selected stream, without sharing it with
      // background windows or DeskHub previews.
      if (props->stream_window_open_ && props->last_focused_stream_ && props->control_mouse_) {
        deferred_local_session_ = props;
        deferred_send_failures_ = 0;
        ++deferred;
      } else {
        ++skipped;
      }
      continue;
    }

<<<<<<< origin/mcp
    const int ret = SendToViewer(*props, text);
    ++viewers;
    if (ret == 0) HoldChange(*props, change);
    if (ret != 0) {
      LOG_WARN("Failed to send clipboard data, ret={}", ret);
      result = ret;
      ++failed;
      // Lỗi ở một phiên không chặn các phiên còn lại. Lỗi có thể chỉ là tạm thời
      // (kênh dữ liệu chưa sẵn sàng ngay sau khi nối lại hay lúc cửa sổ stream
      // vừa nhận focus), mà các lần poll sau thấy clipboard không đổi nên sẽ
      // không gửi lại. Vì vậy phiên xem đang giữ focus và quyền điều khiển được
      // giữ làm bản hoãn, để SendDeferredLocalText thử lại với cùng giới hạn số
      // lần như bản hoãn thường; lần lỗi này đã tính là lần thứ nhất.
      if (props->stream_window_open_ && props->last_focused_stream_ && props->control_mouse_) {
        deferred_local_session_ = props;
        deferred_send_failures_ = 1;
      } else {
        // Phiên không có cửa sổ stream giữ focus (đang điều khiển trên DeskHub
        // wall) chưa được ghi nhận là giữ văn bản này, nên RelayTextToViewers thử
        // gửi lại ở các lần kiểm tra sau.
        relay_pending_ = true;
        relay_failures_ = 1;
      }
    }
  }

  lock.unlock();
  // Chỉ ghi nhận đã giao khi mọi phiên xem đều nhận được; phiên lỗi tự ghi nhận
  // khi lần thử lại của bản hoãn thành công.
  if (failed == 0 && viewers > 0) RecordViewerSync();
  if (include_controllers) {
    for (const auto& id : owner_.ConnectedControllers()) {
      ++controllers;
      const int ret = SendToController(id, text);
      if (ret != 0) result = ret;
    }
=======
    if (SendToViewer(*props, text) != 0)
      ReportTextError(remote_id, text.size(), 0);
  }

  lock.unlock();
  for (const auto& id : owner_.ConnectedControllers()) {
    if (owner_.IsAuthorizedController(id) && SendToController(id, text) != 0)
      ReportTextError(id, text.size(), 0);
>>>>>>> a427a022
  }
}

<<<<<<< origin/mcp
  CLIPBOARD_LOG("Clipboard sent: {} bytes, viewers={} failed={} deferred={} skipped={} "
                "controllers={} ret={}",
                text.size(), viewers, failed, deferred, skipped, controllers, result);
  return result;
=======
void ClipboardController::ReportTextError(const std::string& remote, size_t bytes, size_t limit) {
  const auto revision = clipboard_revision_.load();
  std::lock_guard lock(file_progress_mutex_);
  if (text_notice_revision_ == revision) return;
  text_notice_revision_ = revision;
  LOG_WARN("Clipboard text not sent: bytes={}, limit={}", bytes, limit);
  Notification notice;
  notice.id = ++next_file_progress_id_;
  notice.started = notice.updated = std::chrono::steady_clock::now();
  notice.transfer.status = file_transfer::ReceiveStatus::Failed;
  notice.text_error = TextSyncError{remote, bytes, limit};
  text_notice_ = std::move(notice);
}

std::optional<ClipboardController::Notification> ClipboardController::NotificationSnapshot() {
  std::lock_guard lock(file_progress_mutex_);
  if (text_notice_) return text_notice_;
  return file_progress_;
}

void ClipboardController::DismissNotification(uint64_t id) {
  std::lock_guard lock(file_progress_mutex_);
  if (text_notice_ && text_notice_->id == id) {
    text_notice_.reset();
    return;
  }
  if (!file_progress_ || file_progress_->id != id) return;
  dismissed_file_progress_id_ = id;
  file_progress_.reset(); file_progress_session_.reset();
>>>>>>> a427a022
}

} // namespace crossdesk
