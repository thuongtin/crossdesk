// Driver của cổng smoke phát hành (test_release_smoke.h), chạy trên luồng GUI mỗi tick.
//
// Host: kiểm thiết bị đang dùng đúng là bản tổng hợp và bản ghi lại, rồi mới mở listener LAN
// trên đúng địa chỉ và cổng cấu hình. Host chỉ trả lời clipboard sau khi đã nhận đủ một vòng
// input mẫu, nên controller nhận được câu trả lời cũng là bằng chứng input đã tới host.
//
// Controller: nối LAN, gửi từng vòng input mẫu và text clipboard theo chu kỳ, đếm khung hình
// liền nhau đã giải mã; đủ khung đúng kích thước thì thu nhỏ rồi phóng lại vùng hình để kiểm luồng
// nhỏ theo cửa sổ, rồi bấm tab màn hình 2 và giả một viewer khác đưa host về màn hình 1 để kiểm việc
// đổi màn hình giữa phiên. Sau đó bật, tắt rồi bật lại "Match my screen" và rời đi khi màn hình của host
// đang bị đổi; host chỉ đạt khi đã trả màn hình về chế độ gốc. Đạt khi xong các bước đó và nhận được câu
// trả lời clipboard. Khi hồ sơ có vết gõ (test_release_smoke_typing.h), controller phát hết vết qua hàng đợi
// của lớp bắt phím rồi mới gửi vòng input đầu, và host ghi lại phím cùng chữ nhận được để script dựng lại văn bản.
//
// Cả hai ghi smoke-report.json mỗi khi trạng thái đổi và tự thoát khi xong hoặc quá hạn.

#include "runtime/test_release_smoke.h"

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

#include "features/clipboard/local_clipboard.h"
#include "network/lan/lan_identity.h"
#include "rd_log.h"
#include "runtime/gui_runtime.h"

namespace crossdesk {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;
using std::chrono::seconds;

constexpr auto kInputInterval = seconds(2);
constexpr auto kCopyInterval = seconds(3);
constexpr auto kConnectInterval = seconds(4);
constexpr auto kReportInterval = seconds(1);
constexpr auto kTypingInterval = milliseconds(20);
constexpr auto kStartupLimit = seconds(20);
constexpr auto kListenLimit = seconds(10);
constexpr auto kRestoreLimit = seconds(10);

struct DriverState {
  bool started = false;
  bool finished = false;
  Clock::time_point start{};
  Clock::time_point deadline{};
  Clock::time_point next_report{};
  release_smoke::Report report;
  std::string written;
  // Host.
  bool accepting = false;
  bool controller_seen = false;
  Clock::time_point controller_left{};
  bool display_matched = false;
  std::string answered;
  unsigned replies = 0;
  // Controller.
  std::string session_key;
  Clock::time_point next_connect{};
  Clock::time_point next_input{};
  Clock::time_point next_copy{};
  unsigned copies = 0;
  std::optional<release_smoke::ResizeCheck> resize;
  std::optional<release_smoke::SwitchCheck> display_switch;
  std::optional<release_smoke::MatchCheck> match;
  bool typing_loaded = false;
  std::optional<HostPlatform> typing_old_peer;  // Hệ điều hành của host bản cũ đang giả lập.
  HostPlatform typing_real_platform = HostPlatform::Unknown;
  std::vector<release_smoke::TypingStep> typing;
  Clock::time_point next_typing{};
};

DriverState& SharedState() {
  static DriverState state;
  return state;
}

void Publish(DriverState& state, Clock::time_point now, bool force = false) {
  state.report.elapsed_ms = static_cast<std::uint64_t>(
      std::chrono::duration_cast<milliseconds>(now - state.start).count());
  // elapsed_ms đổi mỗi tick; chỉ ghi lại khi phần còn lại đổi hoặc tới chu kỳ báo cáo.
  auto stable = state.report;
  stable.elapsed_ms = 0;
  auto key = release_smoke::ReportJson(stable);
  if (!force && key == state.written && now < state.next_report) return;
  state.written = std::move(key);
  state.next_report = now + kReportInterval;
  release_smoke::WriteReport(state.report);
}

}  // namespace

class TestReleaseSmoke::Driver {
 public:
  explicit Driver(GuiRuntime& runtime)
      : runtime_(runtime), config_(release_smoke::CurrentConfig()), state_(SharedState()) {}

  void Poll() {
    const auto now = Clock::now();
    if (!state_.started) {
      state_.started = true;
      state_.start = now;
      state_.deadline = now + seconds(config_.deadline_seconds);
      state_.report.role = config_.role;
      state_.report.state = "running";
      Publish(state_, now, true);
    }
    if (state_.finished) return;
    if (!RealDevicesAbsent()) return;
    if (config_.role == release_smoke::Role::kHost)
      PollHost(now);
    else
      PollController(now);
    if (state_.finished) return;
    if (now >= state_.deadline) {
      Finish(now, "timeout", Missing());
      return;
    }
    Publish(state_, now);
  }

 private:
  // Một thiết bị thật xuất hiện nghĩa là seam bị hỏng: dừng ngay, trước khi nó kịp dùng.
  bool RealDevicesAbsent() {
    auto& devices = runtime_.devices_;
    if (devices.screen_capturer_ && !release_smoke::IsSynthetic(devices.screen_capturer_)) {
      Finish(Clock::now(), "failed", "real_screen_capturer");
      return false;
    }
    if (devices.keyboard_capturer_ && !release_smoke::IsRecording(devices.keyboard_capturer_)) {
      Finish(Clock::now(), "failed", "real_keyboard");
      return false;
    }
    std::lock_guard lock(devices.mouse_controller_mutex_);
    if (devices.mouse_controller_ && !release_smoke::IsRecording(devices.mouse_controller_)) {
      Finish(Clock::now(), "failed", "real_mouse_controller");
      return false;
    }
    return true;
  }

  void PollHost(Clock::time_point now) {
    auto& report = state_.report;
    if (!state_.accepting) {
      if (!runtime_.LanAvailable()) {
        if (now - state_.start > kStartupLimit) Finish(now, "failed", "lan_unavailable");
        return;
      }
      if (runtime_.devices_.EnsureCaptureReady() != 0) {
        Finish(now, "failed", "capture_init");
        return;
      }
      // Chỉ mở listener khi màn hình tổng hợp và bàn phím chỉ ghi lại đã chắc chắn đang dùng. Chuột
      // tạo lúc phiên bắt đầu; RealDevicesAbsent() dừng lượt chạy ngay khi thấy chuột thật.
      if (!release_smoke::IsSynthetic(runtime_.devices_.screen_capturer_)) {
        Finish(now, "failed", "real_screen_capturer");
        return;
      }
      if (!release_smoke::IsRecording(runtime_.devices_.keyboard_capturer_)) {
        Finish(now, "failed", "real_keyboard");
        return;
      }
      if (!AddressAvailable()) {
        Finish(now, "failed", "address_unavailable");
        return;
      }
      try {
        runtime_.lan_->SetAccepting(true);
      } catch (const std::exception& error) {
        LOG_ERROR("Release smoke listener refused: {}", error.what());
        Finish(now, "failed", "lan_password");
        return;
      }
      state_.accepting = true;
    }
    report.listening = runtime_.lan_ && runtime_.lan_->listening();
    if (!report.listening && runtime_.lan_ && !runtime_.lan_->ListenerError(config_.address).empty() &&
        now - state_.start > kListenLimit) {
      // Thường là cổng đang bận; script chọn cổng khác rồi chạy lại.
      Finish(now, "failed", "listen_failed");
      return;
    }

    const bool connected = !runtime_.ConnectedControllers().empty();
    if (connected) state_.controller_seen = report.connected = true;

    // Màn hình khởi động ở chế độ một lần chạy đã chết để lại; chỉ tính là đã đổi khi viewer này xin đổi.
    const auto& displays = release_smoke::DisplayModes();
    if (!report.recover_ok) report.recover_ok = displays.AtOriginal();
    else if (connected && displays.Matched()) state_.display_matched = true;

    report.input_events = release_smoke::Inputs().Total();
    report.typing_events = release_smoke::Typing().Total();
    // Nhật ký chỉ thêm chứ không bớt, nên một vòng đã đủ thì giữ nguyên kết quả.
    if (!report.input_ok) report.input_ok = release_smoke::AnyRoundInOrder(release_smoke::Inputs().Snapshot());

    if (report.input_ok) {
      const auto text = local_clipboard::Peek();
      if (text != state_.answered && release_smoke::ClipboardMatches(text, config_.clipboard_to_host)) {
        state_.answered = text;
        local_clipboard::Copy(
            release_smoke::ClipboardAttempt(config_.clipboard_to_controller, ++state_.replies));
        report.clipboard_sent = state_.replies;
        report.clipboard_ok = true;
      }
    }

    // Controller ngắt sau khi đạt; host coi đó là kết thúc bình thường của lượt.
    if (connected) state_.controller_left = {};
    if (state_.controller_seen && !connected) {
      if (state_.controller_left == Clock::time_point{}) state_.controller_left = now;
      report.restore_ok = state_.display_matched && displays.AtOriginal();
      // Host trả màn hình sau khi đã dọn phiên, không phải ngay trong nhịp viewer rời đi.
      if (state_.display_matched && !report.restore_ok && now - state_.controller_left < kRestoreLimit) return;
      // Controller bản cũ không xin đổi màn hình, nên không có gì phải trả lại.
      const bool restored = !state_.display_matched || report.restore_ok;
      if (report.input_ok && report.clipboard_ok && report.recover_ok && restored)
        Finish(now, "passed", "");
      else
        Finish(now, "failed", "controller_left:" + Missing());
    }
  }

  void PollController(Clock::time_point now) {
    auto& report = state_.report;
    if (!runtime_.LanAvailable()) {
      if (now - state_.start > kStartupLimit) Finish(now, "failed", "lan_unavailable");
      return;
    }
    auto session = state_.session_key.empty() ? nullptr : runtime_.FindRemoteSession(state_.session_key);
    const bool usable = session && !session->closing_;
    if (!usable && now >= state_.next_connect) {
      state_.next_connect = now + kConnectInterval;
      state_.session_key.clear();
      runtime_.ConnectLan(config_.address, config_.port, config_.password, false, gui_detail::RemoteSession::StartMode{});
      if (runtime_.lan_connecting_) state_.session_key = runtime_.lan_connecting_->key;
      return;
    }
    if (!usable ||
        session->connection_status_.load() != MiniRtcConnectionStatus::MiniRtcConnectionConnected)
      return;

    report.connected = true;
    // Cửa sổ test không bao giờ nhận focus thật; coi phiên như đang được điều khiển.
    session->clipboard_focused_ = true;

    if (!state_.typing_loaded) {
      auto steps = release_smoke::LoadTypingTrace();
      if (!steps) {
        Finish(now, "failed", "typing_trace");
        return;
      }
      state_.typing = std::move(*steps);
      state_.typing_loaded = true;
    }
    // Kênh bàn phím giữ thứ tự: host nhận đủ một vòng input nghĩa là đã nhận hết vết gõ trước đó.
    if (report.typing_steps < state_.typing.size()) {
      PlayTyping(now, *session);
      state_.next_input = now;
    }
    const bool typing_done = report.typing_steps == state_.typing.size();

    if (typing_done && report.input_rounds < release_smoke::kInputRounds && now >= state_.next_input) {
      state_.next_input = now + kInputInterval;
      SendInputScript(state_.session_key, report.input_rounds);
      ++report.input_rounds;
      report.input_frame_version = session->input_frame_version_.load();
    }
    if (now >= state_.next_copy) {
      state_.next_copy = now + kCopyInterval;
      local_clipboard::Copy(release_smoke::ClipboardAttempt(config_.clipboard_to_host, ++state_.copies));
      report.clipboard_sent = state_.copies;
    }
    if (release_smoke::ClipboardMatches(local_clipboard::Peek(), config_.clipboard_to_controller))
      report.clipboard_ok = true;
    // Host chỉ trả lời sau khi nhận đủ input, nên câu trả lời cũng xác nhận input.
    report.input_ok = report.clipboard_ok;

    // Chỉ đếm các khung liền nhau ở kích thước hiện tại: khung sai kích thước trước khi đổi sang
    // kích thước đúng không được góp vào ngưỡng.
    const auto video = session->received_video_stats_.Get();
    if (!report.frames_ok) {
      report.frames = video.same_size;
      report.frame_width = video.width;
      report.frame_height = video.height;
      report.frames_ok = video.same_size >= static_cast<std::uint64_t>(config_.min_frames) &&
                         video.width == config_.width && video.height == config_.height;
    } else {
      // Đủ khung cỡ gốc rồi mới đổi cỡ cửa sổ, nên số khung ở trên được giữ nguyên.
      if (!state_.resize) state_.resize.emplace(config_.width, config_.height);
      state_.resize->Observe(video.width, video.height, video.same_size);
      release_smoke::SessionVideoArea() = state_.resize->Area();
      report.resized_width = state_.resize->Seen().width;
      report.resized_height = state_.resize->Seen().height;
      report.resize_ok = state_.resize->Done();
    }
    // Bản host cũ không có gì để thử ở hai bước sau: bước đó bị bỏ qua và báo cáo giữ false.
    // release_smoke.py chỉ nhận điều đó khi host là một bản build khác.
    const bool can_switch = OffersSecondDisplay(*session);
    if (report.resize_ok && can_switch) CheckDisplaySwitch(*session, video.width, video.height, video.same_size);
    const bool switched = !can_switch || (report.switch_ok && report.follow_ok);
    const bool can_match = OffersSyntheticModes(*session);
    if (report.follow_ok && can_match) CheckMatchScreen(*session, video.width, video.height, video.same_size);
    const bool matched = !can_match || report.match_ok;

    if (report.frames_ok && report.resize_ok && switched && matched && report.clipboard_ok) Finish(now, "passed", "");
  }

  static bool OffersSecondDisplay(gui_detail::RemoteSession& session) {
    std::lock_guard lock(session.remote_version_mutex_);
    return session.display_info_list_.size() > 1;
  }

  // Host smoke bản cũ quảng bá chế độ của màn hình THẬT trên máy build: chỉ bật "Match my screen" khi khoá
  // màn hình đúng là của màn hình tổng hợp, nếu không lượt chạy sẽ đổi độ phân giải của chủ máy.
  static bool OffersSyntheticModes(gui_detail::RemoteSession& session) {
    std::lock_guard lock(session.display_resolution_mutex_);
    const auto& displays = session.display_resolution_.displays;
    return !displays.empty() && displays.front().display_key == release_smoke::SyntheticDisplays::Key(0);
  }

  // Chỉ gọi sau OffersSyntheticModes, nên màn hình đầu chắc chắn có.
  static bool OffersExactSize(gui_detail::RemoteSession& session) {
    std::lock_guard lock(session.display_resolution_mutex_);
    const auto& displays = session.display_resolution_.displays;
    return !displays.empty() && displays.front().custom_limit.has_value();
  }

  void CheckMatchScreen(gui_detail::RemoteSession& session, int width, int height, std::uint64_t same_size) {
    auto& check = state_.match;
    const bool started = check.has_value();
    if (!started) check.emplace(config_.width, config_.height);
    const bool enabled = started && check->Enabled();
    if (OffersExactSize(session)) check->OfferExact();
    check->Observe(width, height, same_size);
    if (check->Enabled() != enabled) release_smoke::WantedMatchScreen() = check->Enabled();
    release_smoke::SessionVideoArea() = check->Area();
    state_.report.match_ok = check->Done();
    state_.report.exact_ok = check->ExactDone();
  }

  void CheckDisplaySwitch(gui_detail::RemoteSession& session, int width, int height, std::uint64_t same_size) {
    using Action = release_smoke::SwitchCheck::Action;
    auto& check = state_.display_switch;
    if (!check)
      check.emplace(release_smoke::VideoArea{config_.width, config_.height},
                    release_smoke::SecondDisplay(config_.width, config_.height));
    check->Observe(session.selected_display_.load(), width, height, same_size);
    const Action action = check->Next();
    if (action == Action::kPickSecond) release_smoke::PickedDisplayTab() = 1;
    if (action == Action::kOtherViewerPicksFirst) {
      // Host nhận yêu cầu này y như của một viewer khác: luồng chung đổi màn hình, còn cửa sổ phiên ở
      // đây không hề được báo là mình đã chọn.
      RemoteAction request{};
      request.type = ControlType::display_id;
      request.d = 0;
      const auto message = request.to_json();
      MiniRtcSendReliableDataFrame(session.peer_, message.data(), message.size(),
                                   session.control_data_label_.c_str());
    }
    state_.report.switch_ok = check->Switched();
    state_.report.follow_ok = check->Followed();
  }

  void PlayTyping(Clock::time_point now, gui_detail::RemoteSession& session) {
    {
      // Trước khi host báo khả năng, mọi host trông như bản cũ.
      std::lock_guard lock(session.remote_version_mutex_);
      if (!session.remote_host_info_received_) return;
    }
    if (now < state_.next_typing) return;
    state_.next_typing = now + kTypingInterval;
    const auto previous = runtime_.controlled_remote_id_;
    runtime_.controlled_remote_id_ = state_.session_key;
    auto& played = state_.report.typing_steps;
    for (std::size_t i = 0; i < release_smoke::kTypingStepsPerTick && played < state_.typing.size(); ++i)
      PlayTypingStep(state_.typing[played++], session);
    runtime_.controlled_remote_id_ = previous;
  }

  void PlayTypingStep(const release_smoke::TypingStep& step, gui_detail::RemoteSession& session) {
    using Kind = release_smoke::TypingStep::Kind;
    auto& devices = runtime_.devices_;
    // Host có thể báo lại khả năng giữa chừng, nên đặt lại cờ trước từng bước.
    if (state_.typing_old_peer) PretendOldPeer(session, *state_.typing_old_peer);
    switch (step.kind) {
      case Kind::kKey:
        devices.captured_keyboard_inputs_.Push({step.key_code, step.key_down, step.scan_code, step.extended});
        devices.DrainCapturedKeyboardInput();
        return;
      case Kind::kText:
        devices.captured_keyboard_inputs_.PushText(step.text);
        devices.DrainCapturedKeyboardInput();
        return;
      case Kind::kHeartbeat:
        runtime_.keyboard_.SendHeartbeat(true);
        return;
      case Kind::kRelease:
        runtime_.keyboard_.ForceReleasePressedKeys();
        return;
      case Kind::kPeerOldWindows:
      case Kind::kPeerOldMac: {
        std::lock_guard lock(session.remote_version_mutex_);
        if (!state_.typing_old_peer) state_.typing_real_platform = session.remote_platform_;
        state_.typing_old_peer = step.kind == Kind::kPeerOldMac ? HostPlatform::MacOS : HostPlatform::Windows;
        return;
      }
      case Kind::kPeerNew: {
        std::lock_guard lock(session.remote_version_mutex_);
        if (state_.typing_old_peer) session.remote_platform_ = state_.typing_real_platform;
        state_.typing_old_peer.reset();
        session.text_input_supported_ = true;
        return;
      }
    }
  }

  static void PretendOldPeer(gui_detail::RemoteSession& session, HostPlatform platform) {
    std::lock_guard lock(session.remote_version_mutex_);
    session.remote_platform_ = platform;
    session.text_input_supported_ = false;
  }

  void SendInputScript(const std::string& key, unsigned round) {
    // SendRemoteInput gửi cho phiên đang được điều khiển; đặt tạm phiên smoke rồi trả lại.
    const auto previous = runtime_.controlled_remote_id_;
    runtime_.controlled_remote_id_ = key;
    for (const auto& event : release_smoke::RoundInput(round)) {
      RemoteAction action{};
      if (event.kind == release_smoke::InputEvent::Kind::kKey) {
        action.type = ControlType::keyboard;
        action.k.key_value = static_cast<decltype(action.k.key_value)>(event.key_code);
        action.k.flag = event.key_down ? KeyFlag::key_down : KeyFlag::key_up;
      } else {
        action.type = ControlType::mouse;
        action.m.x = static_cast<float>(event.x);
        action.m.y = static_cast<float>(event.y);
        action.m.flag = event.kind == release_smoke::InputEvent::Kind::kMouseMove
                            ? MouseFlag::move
                            : event.kind == release_smoke::InputEvent::Kind::kMouseDown
                                  ? MouseFlag::left_down
                                  : MouseFlag::left_up;
      }
      runtime_.SendRemoteInput(action);
    }
    runtime_.controlled_remote_id_ = previous;
  }

  bool AddressAvailable() const {
    for (const auto& item : lan::LocalIpInterfaces(true))
      if (item.address == config_.address) return true;
    return false;
  }

  std::string Missing() const {
    const auto& report = state_.report;
    std::string missing;
    const auto add = [&](const char* part) {
      if (!missing.empty()) missing += ',';
      missing += part;
    };
    if (config_.role == release_smoke::Role::kHost && !report.listening) add("listen");
    if (!report.connected) add("connect");
    if (config_.role == release_smoke::Role::kController && !report.frames_ok) add("frames");
    if (config_.role == release_smoke::Role::kController && !report.resize_ok) add("resize");
    if (config_.role == release_smoke::Role::kController && !report.switch_ok) add("switch");
    if (config_.role == release_smoke::Role::kController && !report.follow_ok) add("follow");
    if (config_.role == release_smoke::Role::kController && !report.match_ok) add("match");
    if (config_.role == release_smoke::Role::kHost && !report.recover_ok) add("recover");
    if (config_.role == release_smoke::Role::kHost && state_.controller_left != Clock::time_point{} &&
        !report.restore_ok)
      add("restore");
    if (report.typing_steps < state_.typing.size()) add("typing");
    if (!report.input_ok) add("input");
    if (!report.clipboard_ok) add("clipboard");
    return missing;
  }

  void Finish(Clock::time_point now, const char* result, const std::string& failure) {
    state_.finished = true;
    // Ghi trước báo cáo cuối: script đọc nhật ký ngay khi thấy báo cáo đó.
    if (config_.role == release_smoke::Role::kHost && !release_smoke::WriteTypingLog())
      LOG_WARN("Release smoke typing log was not written");
    state_.report.state = result;
    state_.report.failure = release_smoke::ReportToken(failure);
    Publish(state_, now, true);
    LOG_INFO("Release smoke {}: {}", result, state_.report.failure);
    if (config_.role == release_smoke::Role::kHost && runtime_.lan_) runtime_.lan_->SetAccepting(false);
    runtime_.exit_ = true;
  }

  GuiRuntime& runtime_;
  const release_smoke::Config& config_;
  DriverState& state_;
};

void TestReleaseSmoke::Poll(GuiRuntime& runtime) {
  if (!release_smoke::Active()) return;
  Driver(runtime).Poll();
}

}  // namespace crossdesk
