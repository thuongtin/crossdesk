#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "display_keeper_checks.h"
#include "gui/runtime/display_restore_record.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "platform/windows/screen_capturer/display_resolution_win.h"
#endif

// Trả lại chế độ màn hình của host sau khi ngắt kết nối, sau khi bị kill và sau khi mở lại ứng dụng. Màn
// hình là giả và sống lâu hơn tiến trình: kill ứng dụng ở bất kỳ bước nào (trước và sau khi ghi file,
// trước và sau khi đổi chế độ) rồi mở lại thì người ngồi ở host phải thấy đúng chế độ họ đã chọn.

namespace {

using namespace crossdesk;
using display_keeper_checks::SeededRng;

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::string(value) == "1";
}

std::string Text(const DisplayResolution& mode) {
  return std::to_string(mode.width) + "x" + std::to_string(mode.height);
}

struct Killed {};

// Chế độ của phiên và chế độ của người ngồi ở host tách hẳn nhau, nên nhìn chế độ là biết ai đã đặt.
const std::vector<DisplayResolution> kSessionModes{{1920, 1080}, {1600, 900}, {1280, 720}, {1024, 768}};
const std::vector<DisplayResolution> kOwnerModes{{3840, 2160}, {2560, 1440}, {2560, 1600}, {1920, 1200}};

bool Contains(const std::vector<DisplayResolution>& modes, const DisplayResolution& mode) {
  return std::find(modes.begin(), modes.end(), mode) != modes.end();
}

// Ứng dụng chỉ xin kích thước, nên hệ điều hành tự chọn tần số quét; người ngồi ở host có thể dùng tần số khác.
constexpr int kSessionRate = 60;
const std::vector<int> kOwnerRates{60, 120, 144};

struct Monitor {
  std::string key;
  DisplayResolution mode, owner_mode;
  int rate = kSessionRate;
  // Chế độ (kể cả tần số quét) mà phiên đang giữ để trả lại.
  std::optional<std::pair<DisplayResolution, int>> captured;
  int density = 0;  // khác 0: màn hình báo cả số pixel (macOS)
  bool present = true;
  bool touched = false;  // người ngồi ở host đã đổi chế độ ngay trong lúc phiên đang giữ màn hình này
  int refusals_left = 0;  // số lần trả lại còn thất bại, luôn ít hơn mức bỏ cuộc
};

class Host {
 public:
  explicit Host(uint64_t seed) : rng_{seed}, seed_(seed) {
    for (int index = rng_.Range(1, 3); index > 0; --index) {
      Monitor monitor;
      monitor.key = "sample-monitor-" + std::to_string(index);
      monitor.mode = monitor.owner_mode = Pick(kOwnerModes);
      monitor.rate = kOwnerRates[rng_.Range(0, 2)];
      monitor.density = rng_.Range(0, 1) ? 2 : 0;
      monitors_.push_back(monitor);
    }
    Start();
  }

  bool Run() {
    for (int step = 0; step < 60 && ok_; ++step) {
      try {
        Step();
      } catch (const Killed&) {
        Start();
      }
    }
    // Hết sự cố: mọi màn hình cắm lại, ứng dụng chạy lại và đứng yên một lúc.
    trouble_ = false;
    for (auto& monitor : monitors_) monitor.present = true;
    if (rng_.Range(0, 1)) Start();
    app_->RestoreAll();
    for (int tick = 0; tick < 2 * RecordedDisplayRestoration::kMaxAttempts; ++tick) Recover();
    for (const auto& monitor : monitors_) {
      ok_ &= Expect(Contains(kOwnerModes, monitor.mode), At() + monitor.key + " is stuck at " + Text(monitor.mode));
      ok_ &= Expect(monitor.touched || monitor.mode == monitor.owner_mode,
                    At() + monitor.key + " is at " + Text(monitor.mode) + ", its owner chose " +
                        Text(monitor.owner_mode));
    }
    ok_ &= Expect(app_->Empty() && !app_->NeedsRecovery(), At() + "restore work left after everything was restored");
    // Bản ghi đã dọn: lần chạy sau không còn gì để trả.
    Start();
    return Expect(!app_->NeedsRecovery(), At() + "a finished restore is still on disk: " + disk_) && ok_;
  }

 private:
  std::string At() const { return "seed " + std::to_string(seed_) + ": "; }
  const DisplayResolution& Pick(const std::vector<DisplayResolution>& modes) {
    return modes[rng_.Range(0, int(modes.size()) - 1)];
  }
  bool Trouble(int one_in) { return trouble_ && rng_.Range(1, one_in) == 1; }
  void MaybeKill() {
    if (Trouble(25)) throw Killed{};
  }

  // Tiến trình mới: bộ nhớ trống, chỉ còn file và màn hình như tiến trình cũ để lại.
  void Start() {
    app_ = std::make_unique<RecordedDisplayRestoration>();
    for (auto& monitor : monitors_) {
      monitor.refusals_left = trouble_ ? rng_.Range(0, 2) : 0;
      monitor.captured.reset();
    }
    app_->Load(disk_, [this](const std::string& text) {
      MaybeKill();
      if (Trouble(12)) return false;
      disk_ = text;
      MaybeKill();
      return true;
    });
  }

  bool SetMode(std::size_t index, DisplayResolution mode, bool restoring, int rate = kSessionRate) {
    auto& monitor = monitors_[index];
    MaybeKill();
    if (!monitor.present) return false;
    if (restoring ? trouble_ && monitor.refusals_left > 0 : Trouble(8)) {
      if (restoring) --monitor.refusals_left;
      return false;
    }
    monitor.mode = mode;
    monitor.rate = rate;
    MaybeKill();
    return true;
  }

  std::vector<DisplayResolutionInfo> Displays() const {
    std::vector<DisplayResolutionInfo> displays;
    for (const auto& monitor : monitors_) {
      if (!monitor.present) continue;
      DisplayResolutionInfo info;
      info.display_id = int(displays.size());
      info.display_key = monitor.key;
      info.current = monitor.mode;
      info.modes = kSessionModes;
      info.modes.insert(info.modes.end(), kOwnerModes.begin(), kOwnerModes.end());
      if (monitor.density)
        info.pixel_size = {monitor.mode.width * monitor.density, monitor.mode.height * monitor.density};
      displays.push_back(std::move(info));
    }
    return displays;
  }

  std::size_t Index(const std::string& key) const {
    return std::find_if(monitors_.begin(), monitors_.end(), [&](const auto& monitor) { return monitor.key == key; }) -
           monitors_.begin();
  }

  void Recover() {
    app_->Recover(Displays(), [&](const DisplayResolutionChange& change, std::optional<DisplayResolution> pixel_size) {
      const auto index = Index(change.display_key);
      const auto& monitor = monitors_[index];
      ok_ &= Expect(Contains(kSessionModes, monitor.mode),
                    At() + "replaced " + Text(monitor.mode) + ", which the person at the host chose");
      ok_ &= Expect(pixel_size.has_value() == (monitor.density != 0) &&
                        (!pixel_size || pixel_size->width == change.resolution.width * monitor.density),
                    At() + "lost the pixel size of the original mode");
      return SetMode(index, change.resolution, true);
    });
  }

  void ChangeFromSession() {
    const auto displays = Displays();
    if (displays.empty()) return;
    const auto& display = displays[rng_.Range(0, int(displays.size()) - 1)];
    const auto index = Index(display.display_key);
    auto& monitor = monitors_[index];
    const auto before = monitor.mode;
    const int rate = monitor.rate;
    // Viewer cũng có thể xin lại đúng kích thước gốc, như khi tắt "Match my screen".
    const auto captured = monitor.captured;
    const bool back = captured && rng_.Range(0, 3) == 0;
    const bool refused = monitor.refusals_left > 0;
    const auto next = back ? captured->first : Pick(kSessionModes);
    bool changed = false;
    const bool accepted = app_->Apply(
        display.CurrentPreference(), next,
        [&]() -> DisplayResolutionRestoration::Restore {
          if (Trouble(20)) return {};
          monitors_[index].captured = {before, rate};
          return [this, index, before, rate] {
            if (!SetMode(index, before, true, rate)) return false;
            monitors_[index].captured.reset();
            return true;
          };
        },
        [&] {
          ok_ &= Expect(disk_.find(display.display_key) != std::string::npos,
                        At() + "changed a display before its original mode was on disk");
          changed = SetMode(index, next, false);
          return changed;
        });
    const bool returned = captured && !monitor.captured;
    ok_ &= Expect(accepted == (changed || (back && returned)), At() + "reported the wrong result of a change");
    ok_ &= Expect(!accepted || monitor.mode == next, At() + "accepted a change that never happened");
    ok_ &= Expect(!accepted || !back || refused || monitor.rate == captured->second,
                  At() + "went back to " + Text(next) + " at " + std::to_string(monitor.rate) + " Hz instead of " +
                      std::to_string(captured ? captured->second : 0) + " Hz");
  }

  void Step() {
    auto& monitor = monitors_[rng_.Range(0, int(monitors_.size()) - 1)];
    switch (rng_.Range(0, 7)) {
      case 0: case 1: case 2: return ChangeFromSession();
      case 3: app_->RestoreAll(); return;
      case 4: return Recover();
      case 5:
        // Người ngồi ở host tự đổi chế độ. Phiên đang giữ màn hình thì khi ngắt nó về chế độ lúc bắt đầu
        // phiên (hành vi sẵn có), nên khi đó chỉ đòi không kẹt ở chế độ của phiên.
        if (!monitor.present) return;
        if (!app_->Empty() || app_->NeedsRecovery()) monitor.touched = true;
        monitor.mode = monitor.owner_mode = Pick(kOwnerModes);
        monitor.rate = kOwnerRates[rng_.Range(0, 2)];
        return;
      case 6: monitor.present = !monitor.present; return;
      default: throw Killed{};
    }
  }

  SeededRng rng_;
  uint64_t seed_;
  std::vector<Monitor> monitors_;
  std::string disk_;
  std::unique_ptr<RecordedDisplayRestoration> app_;
  bool trouble_ = true, ok_ = true;
};

DisplayResolutionInfo Sample(const std::string& key, DisplayResolution mode) {
  DisplayResolutionInfo info;
  info.display_key = key;
  info.current = mode;
  info.modes = kOwnerModes;
  return info;
}

bool Examples() {
  bool ok = true;
  const DisplayResolution original{3840, 2160}, matched{1920, 1080};
  auto display = Sample("sample-monitor", original);
  std::string disk;
  const auto save = [&](const std::string& text) { disk = text; return true; };
  const auto change = [&](RecordedDisplayRestoration& app) {
    const auto before = display.current;
    return app.Apply(display.CurrentPreference(), matched,
                     [&] { return DisplayResolutionRestoration::Restore([&, before] { display.current = before; return true; }); },
                     [&] { display.current = matched; return true; });
  };
  {
    RecordedDisplayRestoration app;
    app.Load("", save);
    ok &= Expect(change(app) && display.current == matched, "the change was refused");
  }  // bị kill: không có lệnh trả lại nào chạy
  const auto crashed = disk;
  const auto recover = [&](const std::string& text, int rounds, bool works) {
    int calls = 0;
    RecordedDisplayRestoration app;
    app.Load(text, save);
    for (int round = 0; round < rounds; ++round)
      app.Recover({display}, [&](const DisplayResolutionChange& request, std::optional<DisplayResolution>) {
        ++calls;
        if (works) display.current = request.resolution;
        return works;
      });
    return calls;
  };
  ok &= Expect(recover(crashed, 3, true) == 1 && display.current == original, "a crash left the host at 1920x1080");
  ok &= Expect(recover(disk, 3, true) == 0, "the restored mode is still on disk");
  // Người ngồi ở host đã tự chọn chế độ khác sau khi ứng dụng chết.
  display.current = {2560, 1440};
  ok &= Expect(recover(crashed, 3, true) == 0 && display.current == DisplayResolution{2560, 1440},
               "replaced the mode that the person at the host chose after the crash");
  // Chưa trả được thì người đó đã chọn chế độ khác, rồi một viewer lại đổi: chế độ gốc là chế độ họ vừa chọn.
  const DisplayResolution chosen{2560, 1440};
  display.current = matched;
  {
    RecordedDisplayRestoration app;
    app.Load(crashed, save);
    app.Recover({display}, [](const DisplayResolutionChange&, std::optional<DisplayResolution>) { return false; });
    display.current = chosen;
    ok &= Expect(change(app), "the change after a failed recovery was refused");
  }
  ok &= Expect(recover(disk, 3, true) == 1 && display.current == chosen,
               "a second crash brought back a mode that its owner had replaced: " + Text(display.current));
  // Giữa phiên người đó chọn một chế độ, viewer lại đổi, rồi người đó chọn lại đúng chế độ ấy: đó không phải
  // chế độ do phiên đặt, nên ứng dụng chết lúc này thì lần mở sau để yên.
  display.current = original;
  {
    RecordedDisplayRestoration app;
    app.Load("", save);
    ok &= Expect(change(app), "the first change was refused");
    display.current = chosen;
    ok &= Expect(change(app), "the second change was refused");
    display.current = chosen;
  }
  ok &= Expect(recover(disk, 3, true) == 0 && display.current == chosen,
               "replaced the mode that the person at the host chose during the session");
  // Hai chế độ cùng kích thước khác tần số quét: xin lại kích thước gốc phải về đúng tần số gốc.
  display.current = original;
  int rate = 144;
  {
    RecordedDisplayRestoration app;
    app.Load("", save);
    const auto resize = [&](DisplayResolution next) {
      const auto before = display.current;
      const int before_rate = rate;
      return app.Apply(display.CurrentPreference(), next,
                       [&] {
                         return DisplayResolutionRestoration::Restore([&, before, before_rate] {
                           display.current = before;
                           rate = before_rate;
                           return true;
                         });
                       },
                       [&] {
                         display.current = next;
                         rate = kSessionRate;
                         return true;
                       });
    };
    ok &= Expect(resize(matched) && rate == kSessionRate && !app.Empty(), "the change to the viewer's size was refused");
    ok &= Expect(resize(original) && display.current == original && rate == 144 && app.Empty(),
                 "asking for the original size came back at " + std::to_string(rate) + " Hz");
  }
  ok &= Expect(recover(disk, 3, true) == 0, "the mode that was already given back is still on disk");
  // Chế độ gốc không đặt lại được nữa: thử vài lần rồi thôi, không làm chớp màn hình mãi.
  display.current = matched;
  ok &= Expect(recover(crashed, 100, false) == RecordedDisplayRestoration::kMaxAttempts, "kept retrying forever");
  // Không ghi được đĩa thì không đổi màn hình.
  display.current = original;
  for (const bool loaded : {true, false}) {
    RecordedDisplayRestoration app;
    if (loaded) app.Load("", [](const std::string&) { return false; });
    ok &= Expect(!change(app) && display.current == original, "changed a display that a crash would leave changed");
  }
  // File hỏng hoặc do phiên bản khác ghi: bỏ qua, không đụng vào màn hình, và vẫn dùng tiếp được.
  display.current = matched;
  std::vector<std::string> broken{"", "{", "[]", "null", "{\"version\":2}", "{\"version\":\"1\"}", "{\"version\":1}",
                                  "{\"version\":1,\"displays\":5,\"changed_to\":[]}",
                                  "{\"version\":1,\"displays\":[],\"changed_to\":[[1]]}", std::string(100000, '[')};
  for (std::size_t length = 1; length + 2 < crashed.size(); length += 7) broken.push_back(crashed.substr(0, length));
  for (const auto& text : broken)
    ok &= Expect(recover(text, 2, true) == 0 && display.current == matched, "acted on a broken record: " + text.substr(0, 60));
  return ok;
}

#ifdef _WIN32
// Windows: chế độ gốc nằm trong registry, kể cả khi ứng dụng đổi chế độ tạm thời rồi chết. Màn hình dưới đây
// là giả: hai hàm Win32 được thay bằng hàm đọc và ghi các biến này, không màn hình nào bị đụng tới.
DEVMODEW fake_current, fake_registry;
std::vector<DEVMODEW> fake_modes;
int fake_resets = 0, fake_mode_changes = 0;
bool fake_refuses_reset = false, fake_refuses_modes = false;

DEVMODEW Mode(int width, int height, int frequency) {
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  mode.dmPelsWidth = width;
  mode.dmPelsHeight = height;
  mode.dmBitsPerPel = 32;
  mode.dmDisplayFrequency = frequency;
  return mode;
}

BOOL WINAPI FakeEnumerate(LPCWSTR, DWORD index, DEVMODEW* mode) {
  if (index == ENUM_CURRENT_SETTINGS) return *mode = fake_current, TRUE;
  if (index == ENUM_REGISTRY_SETTINGS) return *mode = fake_registry, TRUE;
  if (index >= fake_modes.size()) return FALSE;
  return *mode = fake_modes[index], TRUE;
}

LONG WINAPI FakeChange(LPCWSTR, DEVMODEW* mode, HWND, DWORD flags, LPVOID) {
  if (flags == CDS_TEST) return fake_refuses_modes ? DISP_CHANGE_BADMODE : DISP_CHANGE_SUCCESSFUL;
  if (flags != 0) return DISP_CHANGE_BADFLAGS;  // ghi registry là giữ lựa chọn của một phiên mãi mãi
  if (!mode) {
    ++fake_resets;
    if (fake_refuses_reset) return DISP_CHANGE_FAILED;
    fake_current = fake_registry;
    return DISP_CHANGE_SUCCESSFUL;
  }
  ++fake_mode_changes;
  if (fake_refuses_modes) return DISP_CHANGE_FAILED;
  fake_current = *mode;
  return DISP_CHANGE_SUCCESSFUL;
}

bool WindowsRecovery() {
  const WindowsResolutionApi api{&FakeEnumerate, &FakeChange};
  const DisplayResolution original{2560, 1440};
  const auto recover = [&](DEVMODEW registry, bool refuses_reset, bool refuses_modes) {
    fake_modes = {Mode(2560, 1440, 60), Mode(2560, 1440, 144), Mode(1920, 1080, 60), Mode(1280, 720, 60)};
    fake_registry = registry;
    fake_current = Mode(1280, 720, 60);
    fake_resets = fake_mode_changes = 0;
    fake_refuses_reset = refuses_reset;
    fake_refuses_modes = refuses_modes;
    return RecoverWindowsResolutionMode(L"sample", original, api);
  };
  const auto at = [](int width, int height) {
    return int(fake_current.dmPelsWidth) == width && int(fake_current.dmPelsHeight) == height;
  };
  bool ok = Expect(recover(Mode(2560, 1440, 144), false, false) && at(2560, 1440) &&
                       fake_current.dmDisplayFrequency == 144 && fake_resets == 1 && fake_mode_changes == 0,
                   "Windows did not go back to the exact mode in the registry");
  // Người dùng cũng chỉ đổi tạm thời: registry ghi cỡ khác, về đó là về sai chế độ.
  ok &= Expect(recover(Mode(1920, 1080, 60), false, false) && at(2560, 1440) && fake_resets == 0,
               "Windows went back to a registry mode that was not the original one");
  ok &= Expect(recover(Mode(2560, 1440, 60), true, false) && at(2560, 1440) && fake_mode_changes == 1,
               "Windows gave up after a refused reset");
  ok &= Expect(!recover(Mode(2560, 1440, 60), true, true) && at(1280, 720),
               "Windows reported a mode that was never applied");
  return ok;
}
#endif

}  // namespace

int main() {
  bool ok = Examples();
#ifdef _WIN32
  ok &= WindowsRecovery();
#endif
  const uint64_t seeds = LongMode() ? 40000 : 4000;
  int failures = 0;
  for (uint64_t seed = 1; seed <= seeds && failures < 5; ++seed) failures += !Host(seed).Run();
  if (!ok || failures) return 1;
  std::cout << "display_restore_record_test passed\n";
  return 0;
}
