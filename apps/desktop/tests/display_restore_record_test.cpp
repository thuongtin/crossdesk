#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "display_keeper_checks.h"
#include "gui/runtime/display_restore_record.h"
#include "platform/windows/screen_capturer/display_placement.h"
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

struct NativeMode {
  DisplayResolution size;
  int rate = kSessionRate;
  int density = 0;  // khác 0: màn hình báo cả số pixel (macOS)
};

struct Monitor {
  std::string key;
  DisplayResolution mode, owner_mode;
  int rate = kSessionRate;
  std::optional<NativeMode> captured;  // chế độ mà phiên đang giữ để trả lại
  int density = 0, owner_density = 0;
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
      monitor.density = monitor.owner_density = rng_.Range(0, 1) ? 2 : 0;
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
      ok_ &= Expect(monitor.density == monitor.owner_density, At() + monitor.key + " is stuck at another pixel density");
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
      // Chỉ macOS có mật độ khác nhau cho cùng kích thước, và macOS tự trả chế độ khi tiến trình chết.
      if (monitor.captured && monitor.density != monitor.owner_density) Set(monitor, *monitor.captured);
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

  static void Set(Monitor& monitor, const NativeMode& mode) {
    monitor.mode = mode.size;
    monitor.rate = mode.rate;
    monitor.density = mode.density;
  }

  bool SetMode(std::size_t index, const NativeMode& mode, bool restoring) {
    auto& monitor = monitors_[index];
    MaybeKill();
    if (!monitor.present) return false;
    if (restoring ? trouble_ && monitor.refusals_left > 0 : Trouble(8)) {
      if (restoring) --monitor.refusals_left;
      return false;
    }
    Set(monitor, mode);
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
      ok_ &= Expect(pixel_size.has_value() == (monitor.owner_density != 0) &&
                        (!pixel_size || pixel_size->width == change.resolution.width * monitor.owner_density),
                    At() + "lost the pixel size of the original mode");
      return SetMode(index, {change.resolution, kSessionRate, monitor.owner_density}, true);
    });
  }

  void ChangeFromSession() {
    const auto displays = Displays();
    if (displays.empty()) return;
    const auto& display = displays[rng_.Range(0, int(displays.size()) - 1)];
    const auto index = Index(display.display_key);
    auto& monitor = monitors_[index];
    const NativeMode before{monitor.mode, monitor.rate, monitor.density};
    // Viewer cũng có thể xin lại đúng kích thước gốc, như khi tắt "Match my screen".
    const auto captured = monitor.captured;
    const bool back = captured && rng_.Range(0, 3) == 0;
    const bool refused = monitor.refusals_left > 0;
    NativeMode next{back ? captured->size : Pick(kSessionModes), kSessionRate, monitor.density};
    // Viewer vừa kết nối đòi cả số pixel mà nó đã nhớ, có khi khác mật độ của chế độ gốc.
    std::optional<DisplayResolution> pixel_size;
    if (monitor.density && rng_.Range(0, 1)) {
      next.density = rng_.Range(1, 2);
      pixel_size = {next.size.width * next.density, next.size.height * next.density};
    }
    const bool original = back && (!pixel_size || next.density == captured->density);
    bool changed = false;
    const bool accepted = app_->Apply(
        display.CurrentPreference(), next.size, pixel_size,
        [&]() -> DisplayResolutionRestoration::Restore {
          if (Trouble(20)) return {};
          monitors_[index].captured = before;
          return [this, index, before] {
            if (!SetMode(index, before, true)) return false;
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
    ok_ &= Expect(accepted == (changed || (original && returned)), At() + "reported the wrong result of a change");
    ok_ &= Expect(!accepted || monitor.mode == next.size, At() + "accepted a change that never happened");
    ok_ &= Expect(!accepted || !pixel_size || monitor.density == next.density,
                  At() + "accepted " + Text(next.size) + " at another pixel density than the viewer asked for");
    ok_ &= Expect(!accepted || !original || refused || monitor.rate == captured->rate,
                  At() + "went back to " + Text(next.size) + " at " + std::to_string(monitor.rate) +
                      " Hz instead of " + std::to_string(captured ? captured->rate : 0) + " Hz");
  }

  // Windows nhận lệnh rồi mới đổi xong: host chờ thấy chế độ mới thì ghi nhận, chờ mãi không thấy thì quay lui về
  // chế độ ngay trước đó. Trong lúc chờ, ứng dụng có thể bị kill, hoặc viewer cuối cùng rời đi.
  void ChangeLateFromSession() {
    const auto displays = Displays();
    if (displays.empty()) return;
    const auto& display = displays[rng_.Range(0, int(displays.size()) - 1)];
    const auto index = Index(display.display_key);
    auto& monitor = monitors_[index];
    const NativeMode before{monitor.mode, monitor.rate, monitor.density};
    const NativeMode next{Pick(kSessionModes), kSessionRate, monitor.density};
    if (next.size == before.size) return;
    DisplayResolutionRestoration::Restore rollback;
    const bool accepted = app_->Apply(
        display.CurrentPreference(), next.size, std::nullopt,
        [&]() -> DisplayResolutionRestoration::Restore {
          if (Trouble(20)) return {};
          const bool baseline = !monitors_[index].captured;
          if (baseline) monitors_[index].captured = before;
          return [this, index, before, baseline] {
            if (!SetMode(index, before, true)) return false;
            if (baseline) monitors_[index].captured.reset();
            return true;
          };
        },
        [&] {
          ok_ &= Expect(disk_.find(display.display_key) != std::string::npos,
                        At() + "started a late change before its original mode was on disk");
          MaybeKill();
          return monitors_[index].present && !Trouble(8);
        },
        &rollback);
    if (!accepted) return;
    if (!rollback) {
      ok_ &= Expect(monitor.mode == next.size, At() + "accepted a late change that cannot be undone");
      return;
    }
    // Lệnh đã tới driver: ứng dụng có chết lúc này thì màn hình vẫn đổi.
    const bool arrives = rng_.Range(0, 3) != 0;
    if (arrives && monitor.present) Set(monitor, next);
    MaybeKill();
    if (rng_.Range(0, 4) == 0) app_->RestoreAll();
    const NativeMode shown{monitor.mode, monitor.rate, monitor.density};
    if (shown.size == next.size && monitor.captured) return app_->Commit(display.display_key);
    const bool held = monitor.captured.has_value();
    const bool undone = rollback();
    ok_ &= Expect(held || !undone, At() + "undid a change after the original mode was given back");
    ok_ &= Expect(monitor.mode == (undone ? before.size : shown.size) && monitor.rate == (undone ? before.rate : shown.rate),
                  At() + "a late change was undone to " + Text(monitor.mode));
  }

  void Step() {
    auto& monitor = monitors_[rng_.Range(0, int(monitors_.size()) - 1)];
    switch (rng_.Range(0, 9)) {
      case 0: case 1: case 2: return ChangeFromSession();
      case 8: case 9: return ChangeLateFromSession();
      case 3: app_->RestoreAll(); return;
      case 4: return Recover();
      case 5:
        // Người ngồi ở host tự đổi chế độ. Phiên đang giữ màn hình thì khi ngắt nó về chế độ lúc bắt đầu
        // phiên (hành vi sẵn có), nên khi đó chỉ đòi không kẹt ở chế độ của phiên.
        if (!monitor.present) return;
        if (!app_->Empty() || app_->NeedsRecovery()) monitor.touched = true;
        monitor.mode = monitor.owner_mode = Pick(kOwnerModes);
        monitor.rate = kOwnerRates[rng_.Range(0, 2)];
        monitor.density = monitor.owner_density;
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
    return app.Apply(display.CurrentPreference(), matched, std::nullopt,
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
      return app.Apply(display.CurrentPreference(), next, std::nullopt,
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
  // Driver Windows nhận lệnh mà mãi không đổi: quay lui, và bản ghi trên đĩa cũng phải được dọn.
  display.current = original;
  {
    RecordedDisplayRestoration app;
    app.Load("", save);
    const auto late = [&](DisplayResolution next, DisplayResolutionRestoration::Restore& rollback) {
      const auto before = display.current;
      return app.Apply(display.CurrentPreference(), next, std::nullopt,
                       [&, before] { return DisplayResolutionRestoration::Restore([&, before] { display.current = before; return true; }); },
                       [] { return true; }, &rollback);
    };
    DisplayResolutionRestoration::Restore rollback;
    ok &= Expect(late(matched, rollback) && rollback && !app.Empty(), "a late change was refused");
    ok &= Expect(rollback() && app.Empty() && disk.find("sample-monitor") == std::string::npos,
                 "a change that was undone is still on disk: " + disk);
    // Lần đổi sau trong cùng phiên quay lui về chế độ ngay trước nó, còn chế độ gốc vẫn được giữ.
    ok &= Expect(late(matched, rollback), "the late change after an undone one was refused");
    display.current = matched;
    app.Commit(display.display_key);
    ok &= Expect(late({1280, 720}, rollback), "the second late change was refused");
    display.current = {1280, 720};
    ok &= Expect(rollback() && display.current == matched && !app.Empty(), "a late change was undone past the mode before it");
    // Windows nhận lệnh mà màn hình chưa đổi: vẫn là thất bại, nhưng chưa được trả hay quên chế độ gốc, vì lần
    // đổi ấy còn có thể tới sau.
    RecordedDisplayRestoration waiting;
    std::string saved;
    waiting.Load("", [&](const std::string& text) { saved = text; return true; });
    int restores = 0;
    const auto unseen = [&](std::optional<bool> result) {
      return waiting.Apply(display.CurrentPreference(), {1280, 720}, std::nullopt,
                           [&] { return DisplayResolutionRestoration::Restore([&] { return ++restores > 0; }); },
                           [result] { return result; });
    };
    ok &= Expect(!unseen(std::nullopt) && restores == 0 && !waiting.Empty() && saved.find("sample-monitor") != std::string::npos,
                 "the original mode was dropped while a change could still arrive");
    ok &= Expect(waiting.RestoreAll() && restores == 1 && waiting.Empty(), "a change that never showed up was not undone");
    ok &= Expect(!unseen(false) && restores == 2 && waiting.Empty(), "a refused change was not undone at once");
    // Viewer cuối cùng rời đi trong lúc chờ: chế độ gốc đã được trả, quay lui lúc này là kẹt ở chế độ của phiên.
    ok &= Expect(late({1280, 720}, rollback) && app.RestoreAll() && display.current == original, "the host was not restored");
    ok &= Expect(!rollback() && display.current == original, "a late undo replaced the original mode");
  }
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

// Màn hình tự dời chỗ mỗi khi ứng dụng đổi một chế độ, và thỉnh thoảng người ngồi ở host tự xếp lại. Chỉ
// những màn hình họ đã dời mới được coi là do họ dời, và chỗ họ chọn gần nhất được nhớ qua mọi lần Windows dời.
bool Placements(uint64_t seed) {
  SeededRng rng{seed};
  const auto somewhere = [&] { return DisplayPosition{rng.Range(-3, 3) * 640, rng.Range(-1, 1) * 480}; };
  const std::vector<std::wstring> names{L"sample-1", L"sample-2", L"sample-3"};
  std::map<std::wstring, DisplayPosition> desktop, left;
  std::map<std::wstring, bool> held;
  std::map<std::wstring, std::optional<DisplayPosition>> chosen;
  for (const auto& name : names) desktop[name] = somewhere();
  std::wstring unplugged;
  const auto locate = [&](const std::wstring& name) -> std::optional<DisplayPosition> {
    if (name == unplugged) return std::nullopt;
    return desktop[name];
  };
  DisplayPlacements placements;
  bool ok = true, settling = false;
  // Windows đổi xong trễ: màn hình còn bị dời sau khi lệnh đã trả về, cho tới khi host thấy chế độ mới.
  const auto note_places = [&] {
    for (const auto& other : names)
      if (other != unplugged) left[other] = desktop[other];
  };
  const auto arrive = [&] {
    if (!settling) return;
    for (const auto& other : names)
      if (other != unplugged && rng.Range(0, 1)) desktop[other] = somewhere();
    if (rng.Range(0, 1)) return;
    placements.Settle(locate);
    settling = false;
    note_places();
  };
  for (int step = 0; step < 40; ++step) {
    const auto& name = names[rng.Range(0, 2)];
    arrive();
    switch (rng.Range(0, 4)) {
      case 0:  // người ngồi ở host dời một màn hình
        if (name != unplugged && !settling) desktop[name] = somewhere();
        break;
      case 1:
        unplugged = rng.Range(0, 1) ? name : L"";
        break;
      default:
        if (name != unplugged) {
          // Giữ lần nữa giữa phiên, để quay lui về chế độ ngay trước đó, không được xoá chỗ họ đã chọn.
          const bool first = !held[name];
          ok &= Expect(placements.Hold(name, desktop[name]) == first, "took a repeated hold for the first one");
          if (first) {
            held[name] = true;
            chosen[name].reset();
            left[name] = desktop[name];
          }
        }
        if (settling) note_places();
        for (const auto& other : names)
          if (held[other] && other != unplugged && !(desktop[other] == left[other])) chosen[other] = desktop[other];
        const bool changes = rng.Range(0, 3) != 0, late = rng.Range(0, 1) != 0;
        const bool result = placements.Around(locate, [&] {
          for (const auto& other : names) {
            const auto wish = held[other] ? chosen[other] : std::nullopt;
            ok &= Expect(placements.ChosenByOwner(other) == wish,
                         "placement seed " + std::to_string(seed) + " step " + std::to_string(step) +
                             (wish ? ": forgot where the owner put a display"
                                   : ": took a shift by Windows for a wish of the owner"));
          }
          if (changes)
            for (const auto& other : names)
              if (rng.Range(0, 1)) desktop[other] = somewhere();
          return changes;
        }, [&] { return late; });
        settling = late;
        ok &= Expect(result == changes, "lost the result of a change");
        note_places();
        if (rng.Range(0, 2) == 0) {
          placements.Release(name);
          held[name] = false;
        }
    }
  }
  return ok;
}

#ifdef _WIN32
// Windows: chế độ gốc nằm trong registry, kể cả khi ứng dụng đổi chế độ tạm thời rồi chết. Màn hình dưới đây
// là giả: hai hàm Win32 được thay bằng hàm đọc và ghi các biến này, không màn hình nào bị đụng tới.
DEVMODEW fake_current, fake_registry;
std::vector<DEVMODEW> fake_modes;
int fake_resets = 0, fake_mode_changes = 0;
bool fake_refuses_reset = false, fake_refuses_modes = false, fake_settles_late = false;
std::vector<DEVMODEW> fake_pending;  // lệnh đã nhận mà chưa có hiệu lực, theo đúng thứ tự gửi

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
  // Ghi registry là giữ lựa chọn của một phiên mãi mãi.
  if (flags != 0 && flags != CDS_RESET) return DISP_CHANGE_BADFLAGS;
  if (!mode) {
    ++fake_resets;
    if (fake_refuses_reset) return DISP_CHANGE_FAILED;
    fake_current = fake_registry;
    return DISP_CHANGE_SUCCESSFUL;
  }
  ++fake_mode_changes;
  if (fake_refuses_modes) return DISP_CHANGE_FAILED;
  // Không có CDS_RESET thì Windows bỏ qua lệnh về đúng chế độ mà màn hình đang báo.
  if (flags == 0 && SameWindowsResolutionMode(fake_current, *mode)) return DISP_CHANGE_SUCCESSFUL;
  if (fake_settles_late) return fake_pending.push_back(*mode), DISP_CHANGE_SUCCESSFUL;
  fake_current = *mode;
  return DISP_CHANGE_SUCCESSFUL;
}

void LandFakeChanges() {
  for (const auto& mode : fake_pending) fake_current = mode;
  fake_pending.clear();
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
  // Viewer trả lại chế độ gốc giữa phiên: về đúng tần số quét, và về vị trí gốc, hoặc về chỗ chủ máy đã chọn dù
  // sau đó Windows lại dời màn hình đi.
  auto first = Mode(2560, 1440, 144);
  first.dmPosition = {2560, 0};
  for (const auto chosen : {std::optional<DisplayPosition>{}, std::optional{DisplayPosition{0, 1080}}}) {
    fake_refuses_modes = false;
    fake_current = Mode(1280, 720, 60);
    fake_current.dmPosition = {-1280, 0};
    LateDisplayModes late;
    ok &= Expect(RestoreWindowsResolutionMode(L"sample", "sample", first, chosen, late, api) && at(2560, 1440) &&
                     fake_current.dmDisplayFrequency == 144 && fake_current.dmPosition.x == (chosen ? 0 : 2560) &&
                     fake_current.dmPosition.y == (chosen ? 1080 : 0),
                 chosen ? "Windows did not put a display back where its owner had moved it"
                        : "Windows did not put a shifted display back");
  }
  // Driver nhận lệnh mà chưa đổi xong: đường chờ kiểm sau thì nhận, đường kiểm ngay thì quay lui và báo lỗi.
  for (const bool deferred : {true, false}) {
    const auto before = fake_current;
    fake_settles_late = true;
    fake_mode_changes = 0;
    bool unseen = false;
    const bool accepted = ApplyWindowsResolutionMode(L"sample", {1920, 1080}, api, {}, deferred, &unseen);
    ok &= Expect(unseen && accepted == deferred && fake_mode_changes == (deferred ? 1 : 2) &&
                     SameWindowsResolutionMode(fake_current, before),
                 deferred ? "Windows undid a change that was still settling" : "Windows reported a mode that never appeared");
    // Viewer cuối rời đi đúng lúc này: màn hình còn báo chế độ gốc, nhưng lần đổi kia vẫn sẽ tới.
    using namespace std::chrono_literals;
    const LateDisplayModes::Clock::time_point start{};
    LateDisplayModes late;
    late.Sent("sample", {1920, 1080}, start);
    const auto restore = [&](std::chrono::milliseconds after) {
      return RestoreWindowsResolutionMode(L"sample", "sample", before, {}, late, api, start + after);
    };
    fake_mode_changes = 0;
    ok &= Expect(!restore(0ms) && !restore(1000ms) && fake_mode_changes == 1,
                 "Windows was not sent back exactly once while a change was still on its way");
    LandFakeChanges();
    fake_settles_late = false;
    ok &= Expect(restore(1500ms) && !late.Any() && fake_mode_changes == 1 && SameWindowsResolutionMode(fake_current, before),
                 "Windows stayed in the mode of a viewer who had left");
  }
  // Xin đúng chế độ đang hiện khi một lệnh trước còn đang tới: phải đặt lại chế độ này sau lệnh đó.
  for (const bool in_flight : {true, false}) {
    const auto shown = fake_current;
    fake_settles_late = true;
    fake_pending = {Mode(1920, 1080, 60)};
    bool unseen = false;
    ok &= Expect(ApplyWindowsResolutionMode(L"sample", original, api, {}, true, &unseen, in_flight) && unseen == in_flight,
                 "Windows reported the wrong state of a mode that was already showing");
    LandFakeChanges();
    fake_settles_late = false;
    ok &= Expect(SameWindowsResolutionMode(fake_current, shown) == in_flight,
                 in_flight ? "an earlier change arrived after the mode that was asked for"
                           : "Windows was sent a mode that was already showing");
    fake_current = shown;
  }
  const auto position = LocateWindowsDisplay(api)(L"sample");
  ok &= Expect(position && *position == DisplayPosition{0, 1080}, "Windows reported another position");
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
  for (uint64_t seed = 1; seed <= seeds && failures < 5; ++seed) failures += !Host(seed).Run() || !Placements(seed);
  if (!ok || failures) return 1;
  std::cout << "display_restore_record_test passed\n";
  return 0;
}
