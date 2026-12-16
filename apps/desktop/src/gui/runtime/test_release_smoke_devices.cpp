// Cấu hình và thiết bị thay thế của cổng smoke phát hành (test_release_smoke.h).
//
// Màn hình tổng hợp sinh khung NV12 trên luồng riêng như một capturer thật; chuột và bàn phím
// chỉ ghi lại sự kiện vào InputLog, không bao giờ tiêm vào hệ điều hành và không cài hook bàn
// phím toàn hệ thống. Ngoài Windows và macOS mọi hàm ở đây trả giá trị "không bật".

#include "runtime/test_release_smoke.h"

#include <display_stream_id.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "common/test_profile.h"
#include "device_controller.h"
#include "network/lan/lan_identity.h"
#include "rd_log.h"
#include "screen_capturer.h"

namespace crossdesk::release_smoke {
namespace {

#if (defined(_WIN32) || defined(__APPLE__)) && !defined(__OHOS__)
constexpr bool kSupported = true;
#else
constexpr bool kSupported = false;
#endif

struct State {
  bool active = false;
  Config config;
};

void WriteConfigFailure() {
  Report report;
  report.state = "failed";
  report.failure = "config_invalid";
  WriteReport(report);
}

// Nội dung tệp trong hồ sơ kiểm thử, cắt ở limit + 1 byte để nơi đọc biết tệp quá lớn; nullopt khi không có.
std::optional<std::string> ReadProfileFile(std::string_view name, std::size_t limit) {
  const auto path = platform::TestProfilePath(std::string(name).c_str());
  std::error_code error;
  if (path.empty() || !std::filesystem::is_regular_file(path, error)) return std::nullopt;
  std::ifstream file(path, std::ios::binary);
  std::string text;
  text.resize(limit + 1);
  file.read(text.data(), static_cast<std::streamsize>(text.size()));
  text.resize(static_cast<std::size_t>(file.gcount()));
  return text;
}

// Ghi tạm rồi đổi tên, nên script không bao giờ đọc phải tệp viết dở.
bool WriteProfileFile(std::string_view name, const std::string& text) {
  const auto path = platform::TestProfilePath(std::string(name).c_str());
  if (path.empty()) return false;
  auto temporary = path;
  temporary += ".tmp";
  {
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << text;
    if (!file.flush()) return false;
  }
  std::error_code error;
  std::filesystem::rename(temporary, path, error);
  if (error) LOG_WARN("Release smoke {} write failed: {}", name, error.message());
  return !error;
}

State LoadState() {
  State state;
  if (!kSupported || !platform::TestProfileActive()) return state;
  const auto text = ReadProfileFile(kConfigFile, kMaxConfigBytes);
  if (!text) return state;
  std::string reason;
  auto parsed = ParseConfig(*text, &reason);
  if (!parsed) {
    LOG_ERROR("Release smoke config rejected: {}", reason);
    WriteConfigFailure();
    return state;
  }
  state.active = true;
  state.config = std::move(*parsed);
  LOG_INFO("Release smoke enabled: role={}, frame={}x{}, fps={}",
           state.config.role == Role::kHost ? "host" : "controller", state.config.width,
           state.config.height, state.config.fps);
  return state;
}

const State& CurrentState() {
  static const State state = LoadState();
  return state;
}

class SyntheticScreenCapturer final : public ScreenCapturer {
 public:
  SyntheticScreenCapturer(const SyntheticDisplays& displays, int fps) : displays_(displays), fps_(fps) {}
  ~SyntheticScreenCapturer() override { Stop(); }

  int Init(const int, cb_desktop_data callback) override {
    std::lock_guard lock(mutex_);
    callback_ = std::move(callback);
    return 0;
  }
  int Destroy() override { return Stop(); }
  int Start(bool) override {
    std::lock_guard lock(mutex_);
    if (worker_.joinable()) return 0;
    stopping_ = false;
    worker_ = std::thread([this] { Run(); });
    return 0;
  }
  int Stop() override {
    std::thread worker;
    {
      std::lock_guard lock(mutex_);
      stopping_ = true;
      worker = std::move(worker_);
    }
    wake_.notify_all();
    if (worker.joinable()) worker.join();
    return 0;
  }
  int Pause(int) override {
    paused_ = true;
    return 0;
  }
  int Resume(int) override {
    paused_ = false;
    return 0;
  }
  std::vector<DisplayInfo> GetDisplayInfoList() override {
    // Không gán handle: các đường đọc hay đổi màn hình thật đều bỏ qua màn hình không có handle.
    const VideoArea size = displays_.Current(0), second = displays_.Current(1);
    DisplayInfo first("Synthetic 1", 0, 0, size.width, size.height);
    first.is_primary = true;
    return {first, DisplayInfo("Synthetic 2", size.width, 0, size.width + second.width, second.height)};
  }
  int SwitchTo(int index) override {
    if (index != 0 && index != 1) return -1;
    display_ = index;
    return 0;
  }
  int ResetToInitialMonitor() override { return SwitchTo(0); }
  // Host trên Windows và Linux đọc màn hình này ở mỗi nhịp và đưa lựa chọn của mình theo nó. Bản mặc định luôn
  // trả 0, nên ngay sau khi viewer đổi sang màn hình 2, host kéo lựa chọn về màn hình 1 và bỏ mọi khung của
  // màn hình 2: smoke trên Windows trượt bước đổi màn hình dù capturer thật không có lỗi đó.
  int GetCurrentMonitorIndex() const override { return display_; }
  const char* CaptureMethod() const override { return "synthetic"; }
  ScreenCaptureHealth GetCaptureHealth() override {
    std::lock_guard lock(mutex_);
    return worker_.joinable() ? ScreenCaptureHealth::capturing : ScreenCaptureHealth::unknown;
  }

 private:
  void Run() {
    const auto interval = std::chrono::microseconds(1000000 / fps_);
    std::vector<std::uint8_t> frame;
    std::uint64_t index = 0;
    auto next = std::chrono::steady_clock::now();
    std::unique_lock lock(mutex_);
    while (!stopping_) {
      if (wake_.wait_until(lock, next, [this] { return stopping_; })) break;
      next += interval;
      if (paused_ || !callback_) continue;
      const auto callback = callback_;
      lock.unlock();
      const int display = display_;
      const auto [width, height] = displays_.Current(display);
      FillFrame(index++, width, height, frame);
      callback(frame.data(), static_cast<int>(frame.size()), width, height,
               MakeDisplayStreamId(display).c_str(), nullptr);
      lock.lock();
    }
  }

  const SyntheticDisplays& displays_;
  const int fps_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::thread worker_;
  cb_desktop_data callback_;
  bool stopping_ = false;
  std::atomic<bool> paused_{false};
  std::atomic<int> display_{0};
};

class RecordingMouseController final : public MouseController {
 public:
  int Init(std::vector<DisplayInfo>) override { return 0; }
  int Destroy() override { return 0; }
  int SendMouseCommand(RemoteAction action, int, uint64_t) override {
    if (action.type != ControlType::mouse || action.m.relative) return 0;
    InputEvent event;
    event.x = action.m.x;
    event.y = action.m.y;
    switch (action.m.flag) {
      case MouseFlag::move: event.kind = InputEvent::Kind::kMouseMove; break;
      case MouseFlag::left_down: event.kind = InputEvent::Kind::kMouseDown; break;
      case MouseFlag::left_up: event.kind = InputEvent::Kind::kMouseUp; break;
      default: return 0;
    }
    Inputs().Push(event);
    return 0;
  }
  unsigned ReleasePressedButtons(unsigned mask) override { return mask; }
};

class RecordingKeyboardCapturer final : public KeyboardCapturer {
 public:
  // Không cài hook: bên điều khiển của smoke gửi phím bằng driver, không đọc bàn phím thật.
  int Hook(OnKeyAction, void*) override { return 0; }
  int Unhook() override { return 0; }
  int SendKeyboardCommand(int key_code, bool is_down, uint32_t scan_code, bool extended) override {
    InputEvent event;
    event.kind = InputEvent::Kind::kKey;
    event.key_code = key_code;
    event.key_down = is_down;
    Inputs().Push(event);
    Typing().PushKey(key_code, is_down, scan_code, extended);
    return 0;
  }
  bool SupportsTextInput() const override { return true; }
  int SendTextCommand(const std::string& text, const TextInputContext& context) override {
    // Chữ không kèm phiên của nó thì host vẫn gõ nốt sau khi bên điều khiển ngắt: từ chối để phép chấm báo mất chữ.
    if (!context.can_continue || !context.can_continue()) return -1;
    Typing().PushText(text);
    return 0;
  }
};

}  // namespace

bool Active() { return CurrentState().active; }

const Config& CurrentConfig() { return CurrentState().config; }

InputLog& Inputs() {
  static InputLog log;
  return log;
}

VideoArea& SessionVideoArea() {
  static VideoArea area{CurrentConfig().width, CurrentConfig().height};
  return area;
}

int& PickedDisplayTab() {
  static int tab = -1;
  return tab;
}

std::optional<bool>& WantedMatchScreen() {
  static std::optional<bool> wanted;
  return wanted;
}

SyntheticDisplays& DisplayModes() {
  static SyntheticDisplays displays(CurrentConfig().width, CurrentConfig().height,
                                    CurrentConfig().role == Role::kHost);
  return displays;
}

TypingLog& Typing() {
  static TypingLog log;
  return log;
}

std::optional<std::vector<TypingStep>> LoadTypingTrace() {
  const auto text = ReadProfileFile(kTypingTraceFile, kMaxTypingTraceBytes);
  return text ? ParseTypingTrace(*text) : std::vector<TypingStep>{};
}

bool WriteTypingLog() {
  const auto text = Typing().Text();
  return text.empty() || WriteProfileFile(kTypingLogFile, text);
}

void WriteReport(const Report& report) { WriteProfileFile(kReportFile, ReportJson(report)); }

void Prepare(const std::filesystem::path& lan_directory) {
  if (!Active()) return;
  const auto& config = CurrentConfig();
  try {
    lan::RestrictLocalInterfaces(config.address);
    if (config.role != Role::kHost) return;
    lan::Identity identity(lan_directory);
    identity.Load();
    identity.SetPassword(config.password, lan::Identity::RegisterPassword(config.password));
    identity.SaveListenerMode(false, {{config.address, config.port}});
  } catch (const std::exception& error) {
    // Lỗi của kho danh tính không chứa mật khẩu; driver sẽ báo hỏng vì không nghe được.
    LOG_ERROR("Release smoke LAN preparation failed: {}", error.what());
  }
}

ScreenCapturer* NewScreenCapturer() {
  if (!Active()) return nullptr;
  return new SyntheticScreenCapturer(DisplayModes(), CurrentConfig().fps);
}

MouseController* NewMouseController() { return Active() ? new RecordingMouseController() : nullptr; }

KeyboardCapturer* NewKeyboardCapturer() { return Active() ? new RecordingKeyboardCapturer() : nullptr; }

bool IsSynthetic(const ScreenCapturer* capturer) {
  return dynamic_cast<const SyntheticScreenCapturer*>(capturer) != nullptr;
}

bool IsRecording(const MouseController* controller) {
  return dynamic_cast<const RecordingMouseController*>(controller) != nullptr;
}

bool IsRecording(const KeyboardCapturer* capturer) {
  return dynamic_cast<const RecordingKeyboardCapturer*>(capturer) != nullptr;
}

}  // namespace crossdesk::release_smoke
