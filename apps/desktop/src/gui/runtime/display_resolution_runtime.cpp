#include "runtime/gui_runtime.h"

#include <SDL3/SDL_timer.h>

#include "private_file.h"
#include "rd_log.h"
#include "runtime/test_release_smoke.h"

#ifdef _WIN32
#include "interactive_desktop.h"
#include "platform/windows/screen_capturer/display_resolution_win.h"
#elif defined(__APPLE__)
#include "platform/macos/virtual_display/headless_display_resolution.h"
#elif defined(__linux__) && !defined(__OHOS__)
#include "platform/linux/screen_capturer/display_resolution_linux.h"
#include "platform/linux/screen_capturer/screen_capturer_x11.h"
#endif

namespace crossdesk {
namespace {
// Serialize native queries on transport threads with mode changes on the
// application thread (EnumDisplaySettings also caches its enumeration).
std::mutex native_display_resolution_mutex;

// Các hàm ...Native dưới đây là chỗ duy nhất đọc và đổi màn hình thật. Cổng smoke phát hành dùng màn hình tổng hợp,
// nên không bao giờ đi tiếp xuống các hàm của hệ điều hành.
std::vector<DisplayResolutionInfo> QueryNative(const std::vector<DisplayInfo> &displays) {
  if (release_smoke::Active()) return release_smoke::DisplayModes().Query();
#ifdef _WIN32
  return QueryWindowsDisplayResolutions(displays);
#elif defined(__APPLE__)
  return QueryMacHostResolutions(displays);
#elif defined(__linux__) && !defined(__OHOS__)
  return QueryLinuxDisplayResolutions(displays);
#else
  return {};
#endif
}

std::function<bool()> CaptureNative(const std::vector<DisplayInfo> &displays,
                                    const DisplayResolutionChange &change) {
  if (release_smoke::Active()) return release_smoke::DisplayModes().Capture(change);
#ifdef _WIN32
  return CaptureWindowsDisplayResolution(displays, change);
#elif defined(__APPLE__)
  return CaptureMacHostResolution(displays, change);
#elif defined(__linux__) && !defined(__OHOS__)
  return CaptureLinuxDisplayResolution(displays, change);
#else
  return {};
#endif
}

// recover: trả chế độ gốc do một tiến trình đã chết để lại, thay vì đổi theo yêu cầu của viewer.
// defer_verification: caller tự kiểm kết quả ở các tick sau, vì driver Windows có thể đổi xong trễ.
bool ApplyNative(const std::vector<DisplayInfo> &displays, const DisplayResolutionChange &change,
                 const std::optional<DisplayResolution> &pixel_size, bool recover,
                 bool defer_verification) {
  if (release_smoke::Active()) return release_smoke::DisplayModes().Apply(change, defer_verification);
#ifdef _WIN32
  return ApplyWindowsDisplayResolution(displays, change, recover, defer_verification);
#elif defined(__APPLE__)
  return ApplyMacHostResolution(displays, change, pixel_size);
#elif defined(__linux__) && !defined(__OHOS__)
  return ApplyLinuxDisplayResolution(displays, change);
#else
  return false;
#endif
}

// Windows đã nhận lệnh đổi màn hình này mà chưa ai thấy nó có hiệu lực, nên nó vẫn có thể đổi sau.
bool AwaitsNative(const std::string &display_key) {
  if (release_smoke::Active()) return false;
#ifdef _WIN32
  return WindowsLateModes().Awaits(display_key);
#else
  return false;
#endif
}

// Còn lần đổi nào như vậy không, ở bất kỳ màn hình nào.
bool AwaitsAnyNative() {
  if (release_smoke::Active()) return false;
#ifdef _WIN32
  return WindowsLateModes().Any();
#else
  return false;
#endif
}

// Mọi lần đọc màn hình đều có thể là lần đầu thấy một lần đổi tới trễ. Khi không còn lần đổi nào phải chờ thì chỗ
// của các màn hình lúc này là do Windows xếp, và từ đây chỗ nào lệch đi là do người ngồi ở host dời.
void SettleNative(const std::vector<DisplayResolutionInfo> &displays) {
  if (release_smoke::Active()) return;
#ifdef _WIN32
  auto &late = WindowsLateModes();
  const auto now = LateDisplayModes::Clock::now();
  bool landed = false;
  for (const auto &display : displays) landed |= late.Confirm(display.display_key, display.current, now);
  if (landed && !late.Any()) WindowsDisplayPlacements().Settle(LocateWindowsDisplay());
#endif
}

// Windows chỉ cho đổi chế độ khi desktop của người dùng đang hiện, không phải màn hình khoá hay UAC.
bool DesktopAllowsModeChange() {
#ifdef _WIN32
  return release_smoke::Active() || IsCurrentSessionUserDesktopActive();
#else
  return true;
#endif
}
} // namespace

std::vector<DisplayResolutionInfo> GuiRuntime::QueryHostDisplayResolutions() {
#if defined(__linux__) && !defined(__OHOS__)
  // Màn hình đăng nhập X11 không cho viewer đổi độ phân giải, giống upstream.
  if (greeter_) return {};
#endif
  std::lock_guard lock(native_display_resolution_mutex);
  auto displays = QueryNative(devices_.display_info_list());
  SettleNative(displays);
  return displays;
}

void GuiRuntime::LoadChangedDisplays(const std::filesystem::path &path) {
  std::string text;
  try {
    if (std::filesystem::exists(path)) text = private_file::Read(path);
  } catch (const std::exception &error) {
    LOG_WARN("Could not read the record of changed displays: {}", error.what());
  }
  display_resolution_restoration_.Load(text, [path](const std::string &record) {
    try {
      std::filesystem::create_directories(path.parent_path());
      private_file::Write(path, record);
      return true;
    } catch (const std::exception &error) {
      LOG_WARN("Could not save the record of changed displays: {}", error.what());
      return false;
    }
  });
}

// Trả lại màn hình mà lần chạy trước đổi rồi chết giữa phiên, chưa kịp trả.
void GuiRuntime::RecoverChangedDisplays() {
  const auto now = SDL_GetTicks();
  if (!display_resolution_restoration_.NeedsRecovery() || now < next_display_recovery_) return;
  const auto displays = devices_.display_info_list();
  if (displays.empty() || !DesktopAllowsModeChange()) return;
  // Màn hình đang vắng mặt có thể cắm lại bất cứ lúc nào: thử dày lúc mới chạy, sau đó thưa dần.
  next_display_recovery_ = now + (++display_recovery_rounds_ < 5 ? 2000 : 30000);
  const auto available = QueryHostDisplayResolutions();
  std::lock_guard lock(native_display_resolution_mutex);
  const int restored = display_resolution_restoration_.Recover(
      available, [&](const DisplayResolutionChange &change, const std::optional<DisplayResolution> &pixel_size) {
        return ApplyNative(displays, change, pixel_size, true, false);
      });
  if (restored == 0) return;
  LOG_INFO("Restored {} display mode(s) left by a session that ended abruptly", restored);
  next_display_resolution_poll_ = 0;
}

void GuiRuntime::QueueDisplayResolutionChange(
    const std::string &id, PeerEventHandler *source,
    const DisplayResolutionChange &change) {
  const auto epoch = display_resolution_epoch_.load();
  const auto events = ControllerEvents(id);
  if (events.get() != source || !IsAuthorizedController(id))
    return;
  std::lock_guard lock(display_resolution_commands_mutex_);
  if (display_resolution_commands_.size() >= kMaxDisplayResolutionCommands) {
    LOG_WARN("Display resolution: request={} slot={} queue full", change.request_id, change.display_id);
    return;
  }
  display_resolution_commands_.push_back({id, events, change, epoch});
}

void GuiRuntime::BeginDisplayResolutionStartup(const std::string &id,
                                               PeerEventHandler *source) {
#if defined(__linux__) && !defined(__OHOS__)
  if (greeter_) return;
#endif
  const auto events = ControllerEvents(id);
  if (events.get() != source) return;
  std::lock_guard lock(display_resolution_commands_mutex_);
  auto &initial = initial_display_resolutions_[id];
  if (initial.source.lock() != events) initial = {};
  initial.source = events;
  if (!initial.state.connected)
    initial.generation = ++next_display_resolution_startup_;
  initial.state.Begin(SDL_GetTicks());
}

void GuiRuntime::ReceiveDisplayResolutionStartup(
    const std::string &id, PeerEventHandler *source,
    std::vector<DisplayResolutionPreference> preferences) {
#if defined(__linux__) && !defined(__OHOS__)
  if (greeter_) return;
#endif
  const auto events = ControllerEvents(id);
  if (events.get() != source) return;
  // The Windows host service owns display modes for its mirrored sessions.
  if (UsesHostMirror(id)) preferences.clear();
  std::lock_guard lock(display_resolution_commands_mutex_);
  auto &initial = initial_display_resolutions_[id];
  if (initial.source.lock() != events) initial = {};
  initial.source = events;
  initial.state.Receive(std::move(preferences));
}

bool GuiRuntime::DisplayResolutionsReadyForCapture(const std::string &id) {
  std::lock_guard lock(display_resolution_commands_mutex_);
  const auto now = SDL_GetTicks();
  if (!id.empty()) {
    const auto found = initial_display_resolutions_.find(id);
    return found == initial_display_resolutions_.end() || found->second.state.Ready(now);
  }
  return std::all_of(initial_display_resolutions_.begin(),
      initial_display_resolutions_.end(), [&](const auto &entry) {
        return entry.second.state.Ready(now);
      });
}

bool GuiRuntime::ApplyHostDisplayResolution(DisplayResolutionChange change,
                                            std::optional<DisplayResolution> pixel_size,
                                            DisplayResolutionRestoration::Restore *rollback) {
  // Chế độ phải trả về có thể là một kích thước tự dựng: chỉ có số pixel mới cho biết host dựng lại được nó.
  change.pixel_size = pixel_size;
  const auto available = QueryHostDisplayResolutions();
  const auto selected = std::find_if(available.begin(), available.end(),
      [&](const auto &info) { return SupportsDisplayResolution(info, change); });
  // Unsupported or stale requests must never create a restoration record.
  if (selected == available.end()) {
    if (change.request_id)
      LOG_WARN("Display resolution: request={} slot={} {}", change.request_id, change.display_id,
               FindResolutionDisplay(available, change) ? "unsupported mode" : "target unavailable or replaced");
    return false;
  }
  if (pixel_size && !selected->pixel_size) return false;
  const auto displays = devices_.display_info_list();
  std::lock_guard lock(native_display_resolution_mutex);
  // Còn một lần đổi khác đang tới thì nó sẽ đưa màn hình đi khỏi chế độ đang hiện: phải đặt lại chế độ này sau nó.
  if (selected->current == change.resolution && (!pixel_size || selected->pixel_size == pixel_size) &&
      !AwaitsNative(change.display_key))
    return true;
  if (!DesktopAllowsModeChange()) {
    LOG_WARN("Display resolution: request={} user desktop inactive", change.request_id);
    return false;
  }
  bool attempted = false;
  const bool applied = display_resolution_restoration_.Apply(
      selected->CurrentPreference(), change.resolution, pixel_size,
      [&] { return CaptureNative(displays, change); },
      [&]() -> std::optional<bool> {
        attempted = true;
        if (ApplyNative(displays, change, pixel_size, false, rollback != nullptr)) return true;
        if (AwaitsNative(change.display_key)) return std::nullopt;
        return false;
      },
      rollback);
  if (!applied && !attempted)
    LOG_WARN("Display resolution: request={} cannot preserve original mode for restoration",
             change.request_id);
  return applied;
}

// Đổi màn hình theo yêu cầu của một viewer đang kết nối. Driver Windows có thể đổi xong trễ, nên ở đó chỉ khi
// VerifyWindowsDisplayResolution thấy đúng chế độ mới được nhớ ai đang giữ nó.
bool GuiRuntime::ApplyControllerResolution(PendingDisplayResolution &command) {
  const auto &change = command.change;
  if (change.reason == DisplayResolutionReason::kRelease) {
    matched_displays_.Release(command.remote_id, change.display_key);
    ReturnMatchedDisplays();
    return true;
  }
  command.before = QueryHostDisplayResolutions();
#ifdef _WIN32
  // Dài hơn LateDisplayModes::kSettleTime một nhịp, để lần kiểm cuối chắc chắn đã qua mọi lệnh đứng trước lệnh này.
  constexpr uint64_t kVerificationTimeoutMs = 1600;
  if (!ApplyHostDisplayResolution(change, change.pixel_size, &command.rollback)) return false;
  command.verify_until = SDL_GetTicks() + kVerificationTimeoutMs;
#else
  if (!ApplyHostDisplayResolution(change, change.pixel_size)) return false;
  RememberControllerResolution(command, QueryHostDisplayResolutions());
#endif
  return true;
}

// Nhớ ai đang giữ chế độ vừa đặt; after là các màn hình sau khi đổi xong.
void GuiRuntime::RememberControllerResolution(const PendingDisplayResolution &command,
                                              const std::vector<DisplayResolutionInfo> &after) {
  const auto &change = command.change;
  const auto parked = parked_undos_.Drop(change.display_key);
  if (change.reason == DisplayResolutionReason::kPicked) {
    matched_displays_.Fix(change.display_key);
    return;
  }
  const auto present = [this, id = command.remote_id, events = command.source] {
    const auto source = events.lock();
    return source && source->IsActive() && source == ControllerEvents(id) && IsAuthorizedController(id);
  };
  matched_displays_.Claim(command.remote_id, present, change.display_key, parked ? parked->before : command.before,
                          after);
}

// Viewer bật "Match my screen" đã rời đi mà viewer khác còn xem: màn hình không được kẹt ở cỡ cửa sổ của nó.
void GuiRuntime::ReturnMatchedDisplays() {
  const auto now = int64_t(SDL_GetTicks());
  // Màn hình chưa quay lui xong thì không ở chế độ của ai, và trả lúc này sẽ quên mất viewer còn đang giữ nó.
  if (!parked_undos_.Empty() || !matched_displays_.Abandoned(now) || !DesktopAllowsModeChange()) return;
  const int returned = matched_displays_.Return(
      now, [this] { return QueryHostDisplayResolutions(); },
      [&](const DisplayResolutionChange &change, const std::optional<DisplayResolution> &pixel_size) {
        return ApplyHostDisplayResolution(change, pixel_size);
      });
  if (returned == 0) return;
  LOG_INFO("Returned {} display mode(s) that followed the window of a viewer", returned);
  next_display_resolution_poll_ = 0;
}

bool GuiRuntime::AwaitsDisplayVerification() {
  std::lock_guard lock(display_resolution_commands_mutex_);
  return !display_resolution_commands_.empty() && display_resolution_commands_.front().next_check != 0;
}

// Màn hình này còn đang được quay lui, hoặc chờ desktop hiện lại để quay lui.
bool GuiRuntime::UndoesDisplay(const std::string &display_key) {
  if (parked_undos_.Holds(display_key)) return true;
#ifdef _WIN32
  std::lock_guard lock(display_resolution_commands_mutex_);
  return std::any_of(display_resolution_commands_.begin(), display_resolution_commands_.end(),
      [&](const auto &command) { return command.undo_until && command.change.display_key == display_key; });
#else
  return false;
#endif
}

void GuiRuntime::RestoreHostDisplayResolutions(bool force) {
  const auto epoch = display_resolution_epoch_.load();
  const bool disconnected = epoch != handled_display_resolution_epoch_;
  // Epoch chỉ được đánh dấu đã xử lý khi khôi phục chạy thật (upstream), nên "disconnected" có thể
  // đúng qua nhiều tick. Màn hình theo cửa sổ viewer chỉ được quên đúng một lần cho mỗi epoch, để
  // không xoá chế độ mà viewer mới kết nối vừa nhận trong lúc chờ.
  if (epoch != matched_display_epoch_) {
    matched_display_epoch_ = epoch;
    matched_displays_.Clear();
    parked_undos_.Clear();
  }
  if (display_resolution_restoration_.Empty()) {
    handled_display_resolution_epoch_ = epoch;
    return;
  }
  const auto now = SDL_GetTicks();
  // A disconnect boundary must survive a rapid reconnect. Otherwise retry
  // failed restoration only while idle, without disrupting an active session.
  if (!disconnected && !force &&
      (now < next_display_resolution_restore_ ||
       !ConnectedControllers().empty()))
    return;
  next_display_resolution_restore_ = now + 2000;
  std::lock_guard lock(native_display_resolution_mutex);
  if (!DesktopAllowsModeChange())
    return;
  handled_display_resolution_epoch_ = epoch;
  if (display_resolution_restoration_.RestoreAll())
    LOG_INFO("Restored original display modes after remote control");
  else if (disconnected || force)
    LOG_WARN("Could not restore every display mode; will retry while idle");
  next_display_resolution_poll_ = 0;
}

#ifdef _WIN32
// Only a matching native mode in the reply confirms a live change. Returning
// false keeps the same command at the front of the queue for a later tick.
bool GuiRuntime::VerifyWindowsDisplayResolution(PendingDisplayResolution &command,
                                                RemoteAction &reply) {
  constexpr uint64_t kRetryMs = 100;
  auto &change = reply.resolution_change;
  const auto &displays = reply.display_resolutions;
  const auto *actual = FindResolutionDisplay(displays, change);
  {
    // Chế độ đã hiện mà còn lệnh khác đang tới thì màn hình vẫn có thể đổi thêm lần nữa: chưa nhận.
    std::lock_guard lock(native_display_resolution_mutex);
    change.accepted = actual && actual->current == change.resolution && !AwaitsNative(change.display_key);
    if (change.accepted && command.rollback) display_resolution_restoration_.Commit(change.display_key);
  }
  if (change.accepted) {
    RememberControllerResolution(command, displays);
    return true;
  }

  const auto now = SDL_GetTicks();
  const bool expired = now >= command.verify_until;
  if (!command.next_check || expired) {
    const bool present = std::any_of(displays.begin(), displays.end(),
        [&](const auto &display) { return display.display_id == change.display_id; });
    LOG_INFO("Display resolution: request={} slot={} verification={} reason={} current={}x{}",
             change.request_id, change.display_id, expired ? "timeout" : "pending",
             actual ? "mode mismatch" : present ? "different device" : "output unavailable",
             actual ? actual->current.width : 0, actual ? actual->current.height : 0);
  }
  if (!expired) {
    command.next_check = std::min(now + kRetryMs, command.verify_until);
    return false;
  }

  if (!command.rollback) return true;
  UndoDisplayResolution(command);
  reply.display_resolutions = QueryHostDisplayResolutions();
  return true;
}

// Quay lui một lần đổi mà chưa ai thấy có hiệu lực. Nó vẫn có thể tới sau, nên tới khi màn hình chắc chắn đã về
// thì lệnh này giữ chỗ đầu hàng đợi: không viewer nào đổi hay được trả một màn hình còn đang đổi dở.
void GuiRuntime::UndoDisplayResolution(PendingDisplayResolution command) {
  constexpr uint64_t kRetryMs = 100, kTimeoutMs = 5000;
  // Epoch đã đổi thì RestoreHostDisplayResolutions lo mọi màn hình, và chế độ ngay trước đó đã cũ.
  if (!command.rollback || command.epoch != display_resolution_epoch_.load()) return;
  const auto now = SDL_GetTicks();
  {
    std::lock_guard lock(native_display_resolution_mutex);
    if (!DesktopAllowsModeChange()) {
      LOG_INFO("Display resolution: request={} rollback waits for the user desktop", command.change.request_id);
      command.undo_until = 0;  // khi desktop hiện lại thì quay lui từ đầu, với đủ thời gian
      const auto display_key = command.change.display_key;
      parked_undos_.Park(display_key, std::move(command));
      return;
    }
    // The saved callback checks the native identity again before restoring.
    const bool restored = command.rollback();
    next_display_resolution_poll_ = 0;
    if (!command.undo_until) command.undo_until = now + kTimeoutMs;
    if (restored || !AwaitsNative(command.change.display_key) || now >= command.undo_until) {
      LOG_WARN("Display resolution: request={} rollback={}", command.change.request_id, restored);
      return;
    }
  }
  command.next_check = now + kRetryMs;
  std::lock_guard lock(display_resolution_commands_mutex_);
  display_resolution_commands_.push_front(std::move(command));
}

// Desktop của người dùng đã hiện lại: quay lui nốt những lần đổi dở dang, trước khi nhận yêu cầu mới.
void GuiRuntime::ResumeParkedUndos() {
  if (parked_undos_.Empty() || AwaitsDisplayVerification() || !DesktopAllowsModeChange()) return;
  for (auto &parked : parked_undos_.Take()) UndoDisplayResolution(std::move(parked.second));
}
#endif

// Còn lần đổi nào đang tới thì đọc lại màn hình thật dày, kể cả khi không còn viewer nào: lần đọc đầu tiên sau khi
// nó tới là mốc để phân biệt chỗ do Windows xếp với chỗ mà người ngồi ở host tự dời tới sau đó.
void GuiRuntime::NoticeLateDisplayModes() {
  constexpr uint64_t kNoticeMs = 100;
  const auto now = SDL_GetTicks();
  if (now < next_late_display_check_) return;
  next_late_display_check_ = now + kNoticeMs;
  {
    std::lock_guard lock(native_display_resolution_mutex);
    if (!AwaitsAnyNative()) return;
  }
  QueryHostDisplayResolutions();
}

void GuiRuntime::HandleDisplayResolutionChanges() {
  NoticeLateDisplayModes();
  RecoverChangedDisplays();
  RestoreHostDisplayResolutions();
  std::vector<std::pair<std::string, InitialDisplayResolutions>> initial;
  const auto startup_tick = SDL_GetTicks();
  {
    std::lock_guard lock(display_resolution_commands_mutex_);
    for (const auto &[id, startup] : initial_display_resolutions_) {
      if (!startup.state.NeedsApply(startup_tick)) continue;
      initial.emplace_back(id, startup);
    }
  }
#ifdef _WIN32
  // Keep the startup preferences for the next unlocked desktop. Capture can
  // start at its own deadline so the controller can interact with the lock screen.
  if (!initial.empty() && !IsCurrentSessionUserDesktopActive()) initial.clear();
#endif
  for (const auto &entry : initial) {
    const auto &id = entry.first;
    const auto &startup = entry.second;
    const auto source = startup.source.lock();
    const auto active = [&] {
      if (stopping_ || !source || !source->IsActive() ||
          source != ControllerEvents(id) || !IsAuthorizedController(id))
        return false;
      std::lock_guard lock(display_resolution_commands_mutex_);
      const auto found = initial_display_resolutions_.find(id);
      return found != initial_display_resolutions_.end() &&
             found->second.generation == startup.generation &&
             found->second.source.lock() == source;
    };
    // Connected and metadata callbacks can interleave with this tick. Keep
    // early preferences pending until admission has actually been committed.
    if (!active()) continue;
    std::vector<DisplayResolutionPreference> remaining;
    bool applied = false;
    for (const auto &preference : startup.state.preferences) {
      RestoreHostDisplayResolutions();
      if (!active()) break;
      const auto available = QueryHostDisplayResolutions();
      const auto display = std::find_if(available.begin(), available.end(),
          [&](const auto &info) { return info.display_key == preference.display_key; });
      // Resolve a fresh slot from the native identity: hotplug can reorder the
      // list, and another display must never inherit the remembered mode.
      // Màn hình còn phải quay lui thì để lần thử sau, nếu không hai bên giành nhau đổi nó.
      if (display != available.end() && !UndoesDisplay(display->display_key) &&
          ApplyHostDisplayResolution({display->display_id, display->display_key,
                                      preference.resolution}, preference.pixel_size)) {
        // Chế độ đã nhớ là lựa chọn của người dùng, không phải cỡ theo cửa sổ viewer.
        matched_displays_.Fix(display->display_key);
        applied = true;
      } else {
        remaining.push_back(preference);
      }
    }
    RestoreHostDisplayResolutions();
    {
      std::lock_guard lock(display_resolution_commands_mutex_);
      const auto found = initial_display_resolutions_.find(id);
      if (found != initial_display_resolutions_.end() &&
          found->second.source.lock() == source &&
          found->second.generation == startup.generation) {
        if (!remaining.empty() && startup.state.retry_deadline != 0 &&
            startup_tick >= startup.state.retry_deadline)
          LOG_INFO("Remembered display resolution is unavailable; keeping current mode");
        found->second.state.RetryPending(std::move(remaining), startup_tick);
      }
    }
    if (applied && active())
      AnnounceHostCapabilities(id);
  }
#ifdef _WIN32
  // Startup preferences must finish so capture can start. Queue live mode
  // changes and withhold geometry polls until the isolated frame is confirmed.
  if (DeferDisplayPublication()) return;
  ResumeParkedUndos();
#endif
  // Màn hình còn đang đổi theo yêu cầu đầu hàng đợi thì chưa biết nó đang ở chế độ của ai.
  if (!AwaitsDisplayVerification()) ReturnMatchedDisplays();
  // Keep requests ordered while the Windows driver settles. Never sleep on
  // the application thread or repeat a successful ChangeDisplaySettingsExW.
  std::optional<std::vector<DisplayResolutionInfo>> latest;
  const auto poll_epoch = display_resolution_epoch_.load();
  for (size_t budget = kMaxDisplayResolutionCommands; budget > 0; --budget) {
    PendingDisplayResolution command;
    {
      std::lock_guard lock(display_resolution_commands_mutex_);
      if (display_resolution_commands_.empty()) break;
      if (SDL_GetTicks() < display_resolution_commands_.front().next_check) return;
      command = std::move(display_resolution_commands_.front());
      display_resolution_commands_.pop_front();
    }
    RestoreHostDisplayResolutions();
#ifdef _WIN32
    if (command.undo_until) {
      UndoDisplayResolution(std::move(command));
      continue;
    }
#endif
    const auto source = command.source.lock();
    const auto active = [&] {
      return !stopping_ && command.epoch == display_resolution_epoch_.load() &&
             source && source->IsActive() && source == ControllerEvents(command.remote_id) &&
             IsAuthorizedController(command.remote_id);
    };
    const auto abandoned = [&] {
      if (active()) return false;
#ifdef _WIN32
      // Không quay lui ở đây thì các viewer còn lại phải xem cỡ cửa sổ của người vừa rời đi tới khi tất cả cùng
      // rời đi, vì chưa ai được nhớ là đang giữ chế độ này.
      if (command.change.reason == DisplayResolutionReason::kFitWindow) UndoDisplayResolution(command);
#endif
      latest.reset();
      return true;
    };
    if (abandoned()) continue;
    RemoteAction reply;
    reply.type = ControlType::display_resolution_status;
    auto &change = reply.resolution_change;
    change = command.change;
    if (!command.next_check) {
      LOG_INFO("Display resolution: request={} slot={} requested={}x{}", change.request_id,
               change.display_id, change.resolution.width, change.resolution.height);
      change.accepted = ApplyControllerResolution(command);
      if (change.accepted) {
        // An explicit change wins over a remembered mode still waiting to be applied.
        std::lock_guard lock(display_resolution_commands_mutex_);
        for (auto &[_, startup] : initial_display_resolutions_) {
          std::erase_if(startup.state.preferences, [&](const auto &preference) {
            return preference.display_key == change.display_key;
          });
        }
      }
    }
    reply.display_resolutions = QueryHostDisplayResolutions();
    if (abandoned()) continue;
#ifdef _WIN32
    if (command.verify_until && !VerifyWindowsDisplayResolution(command, reply)) {
      std::lock_guard lock(display_resolution_commands_mutex_);
      display_resolution_commands_.push_front(std::move(command));
      return;
    }
#endif
    const auto *actual = FindResolutionDisplay(reply.display_resolutions, change);
    const auto message = reply.to_json();
    const int result = SendControllerData(command.remote_id, message.data(), message.size(),
                                          control_data_label_.c_str());
    LOG_INFO("Display resolution: request={} slot={} accepted={} present={} current={}x{} send={}",
             change.request_id, change.display_id, change.accepted, actual != nullptr,
             actual ? actual->current.width : 0, actual ? actual->current.height : 0, result);
    if (result != 0)
      LOG_WARN("Display resolution: request={} status send failed, ret={}", change.request_id, result);
    latest = std::move(reply.display_resolutions);
    next_display_resolution_poll_ = 0;
  }
  // The transport can disconnect while a synchronous native mode switch is
  // in progress. Restore that change on this tick as well.
  RestoreHostDisplayResolutions();
  const auto now = SDL_GetTicks();
  bool geometry_changed = false;
#if defined(__linux__) && !defined(__OHOS__)
  const auto generation = ScreenCapturerX11::DisplayGeneration();
  if (now < next_display_resolution_poll_ && generation == last_randr_generation_)
    return;
  last_randr_generation_ = generation;
  next_display_resolution_poll_ = now + 30000;
#else
#ifdef _WIN32
  geometry_changed = display_geometry_changed_.exchange(false);
#endif
  if (!geometry_changed && now < next_display_resolution_poll_)
    return;
  next_display_resolution_poll_ = now + 2000;
#endif
  const auto controllers = ConnectedControllers();
  if (controllers.empty())
    return;
#ifdef _WIN32
  if (DeferDisplayPublication()) return;
#endif
  // Polling and host information must not sample different modes during a
  // topology transition. Reuse the verified reply when one was just sent.
  auto current = latest && poll_epoch == display_resolution_epoch_.load()
      ? std::move(*latest) : QueryHostDisplayResolutions();
  if (!geometry_changed && current == last_display_resolutions_) return;
  last_display_resolutions_ = std::move(current);
  // Re-advertise after local changes/hotplug as well as remote requests. The
  // optional host-info extension is harmless to pre-feature controllers.
  const auto message = BuildHostInformation(false, {}, &last_display_resolutions_);
  for (const auto &id : controllers) {
    if (IsAuthorizedController(id))
      SendHostInformation(id, message);
  }
}

} // namespace crossdesk
