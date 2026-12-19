#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "display_keeper_checks.h"
#include "gui/runtime/display_restore_record.h"
#include "gui/runtime/parked_undos.h"
#include "platform/windows/screen_capturer/late_display_modes.h"

// Driver Windows nhận lệnh đổi chế độ rồi mới đổi xong sau đó. Viewer rời đi, hết giờ chờ hoặc thoát app đúng trong
// khoảng ấy thì host vẫn phải về chế độ của chủ nó. Driver ở đây là giả: nó chạy các lệnh đúng thứ tự, trễ một
// khoảng ngẫu nhiên, và như Windows, nó bỏ qua lệnh về đúng chế độ đang hiện nếu lệnh đó không có CDS_RESET. Máy
// cũng có thể khoá màn hình bất cứ lúc nào, và trong lúc khoá thì không đổi được chế độ nào.

namespace {

using namespace crossdesk;
using display_keeper_checks::SeededRng;
using Clock = LateDisplayModes::Clock;

constexpr int kTick = 50, kSettle = int(LateDisplayModes::kSettleTime.count());

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::string(value) == "1";
}

struct NativeMode {
  DisplayResolution size;
  int rate = 60;
  bool operator==(const NativeMode& other) const { return size == other.size && rate == other.rate; }
};

std::string Text(const NativeMode& mode) {
  return std::to_string(mode.size.width) + "x" + std::to_string(mode.size.height) + "@" + std::to_string(mode.rate);
}

LateDisplayModes::Mode Signature(const NativeMode& mode) {
  return {uint64_t(mode.size.width), uint64_t(mode.size.height), uint64_t(mode.rate)};
}

const std::vector<DisplayResolution> kSessionSizes{{1920, 1080}, {1600, 900}, {1280, 720}, {1024, 768}};
const std::vector<NativeMode> kOwnerModes{{{3840, 2160}, 144}, {{2560, 1440}, 120}, {{2560, 1600}, 60}};

struct Monitor {
  struct Command {
    NativeMode mode;
    int lands_at;
  };
  std::string key;
  NativeMode shown, owner;
  bool slow = false;
  std::deque<Command> queue;
  // Lần gửi về gần nhất chưa bị lệnh khác thay: gửi lại cùng chế độ trước khi nó kịp có hiệu lực là chớp vô ích.
  std::optional<NativeMode> way_back;
  int sent_back = 0;
  // Chế độ phải quay về cho các viewer còn lại; rỗng là không còn nợ ai.
  std::optional<NativeMode> owed;
};

class Host {
 public:
  explicit Host(uint64_t seed) : rng_{seed}, seed_(seed) {
    for (int index = rng_.Range(1, 2); index > 0; --index) {
      Monitor monitor;
      monitor.key = "sample-monitor-" + std::to_string(index);
      monitor.shown = monitor.owner = kOwnerModes[rng_.Range(0, int(kOwnerModes.size()) - 1)];
      monitor.slow = rng_.Range(0, 3) != 0;
      monitors_.push_back(std::move(monitor));
    }
    Start();
  }

  bool Run() {
    for (int step = 0; step < 40 && ok_; ++step) {
      switch (rng_.Range(0, 12)) {
        case 0: LastViewerLeaves(); break;
        case 1: Restart(); break;
        case 2: StartupPreference(); break;
        case 3: ForcedRestore(); break;
        case 4: case 5: Wait(rng_.Range(0, 40) * kTick); break;
        case 6: locked_ = true; break;
        case 7: locked_ = false; break;
        default: LiveChange(); break;
      }
      Wait(rng_.Range(0, 3) * kTick);
    }
    locked_ = false;
    Wait(8000);
    for (const auto& monitor : monitors_)
      ok_ &= Expect(!monitor.owed, At() + monitor.key + " was never put back for the viewers who stayed");
    LastViewerLeaves();
    if (rng_.Range(0, 1)) Restart();
    Wait(20000);
    for (const auto& monitor : monitors_)
      ok_ &= Expect(monitor.shown == monitor.owner && monitor.queue.empty(),
                    At() + monitor.key + " is stuck at " + Text(monitor.shown) + ", its owner chose " + Text(monitor.owner));
    ok_ &= Expect(app_->Empty() && !app_->NeedsRecovery() && !late_->Any(), At() + "restore work never finished");
    ok_ &= Expect(disk_.find("sample-monitor") == std::string::npos, At() + "a finished restore is still on disk");
    return ok_;
  }

 private:
  std::string At() const { return "seed " + std::to_string(seed_) + " at " + std::to_string(now_) + " ms: "; }
  Clock::time_point Now() const { return Clock::time_point{std::chrono::milliseconds(now_)}; }

  void Start() {
    app_ = std::make_unique<RecordedDisplayRestoration>();
    late_ = std::make_unique<LateDisplayModes>();
    app_->Load(disk_, [this](const std::string& text) { disk_ = text; return true; });
    Forget();
    viewers_ = disconnected_ = false;
    next_recovery_ = next_restore_ = now_;
  }

  // ---- driver ----
  void Send(Monitor& monitor, const NativeMode& mode, bool reset) {
    monitor.way_back.reset();
    if (!reset && mode == monitor.shown) return;
    if (!monitor.slow && monitor.queue.empty()) {
      monitor.shown = mode;
      return;
    }
    // Một lệnh có thể treo lâu hơn host chờ, nhưng lệnh kế tiếp thì kéo mọi lệnh trước nó xong theo.
    const int deadline = now_ + kSettle - 1;
    for (auto& command : monitor.queue) command.lands_at = std::min(command.lands_at, deadline);
    const int after = monitor.queue.empty() ? now_ : monitor.queue.back().lands_at;
    const int delay = monitor.queue.empty() ? rng_.Range(1, 60) * kTick : rng_.Range(0, 20) * kTick;
    monitor.queue.push_back({mode, monitor.queue.empty() ? now_ + delay : std::min(after + delay, deadline)});
  }

  // Lệnh trả về là lệnh mà app coi là đã xong sau kSettleTime, nên driver cũng chạy nó trong khoảng đó.
  bool SendBack(Monitor& monitor, const NativeMode& mode, bool reset) {
    ok_ &= Expect(!(monitor.way_back == mode) || now_ - monitor.sent_back >= kSettle,
                  At() + monitor.key + " flashed twice to go back to " + Text(mode));
    Send(monitor, mode, reset);
    for (auto& command : monitor.queue) command.lands_at = std::min(command.lands_at, now_ + kSettle - 1);
    monitor.way_back = mode;
    monitor.sent_back = now_;
    return true;
  }

  void Wait(int duration) {
    for (const int end = now_ + duration; now_ < end;) {
      now_ += kTick;
      Land();
      Tick();
    }
  }

  void Land() {
    for (auto& monitor : monitors_) {
      while (!monitor.queue.empty() && monitor.queue.front().lands_at <= now_) {
        monitor.shown = monitor.queue.front().mode;
        monitor.queue.pop_front();
      }
    }
  }

  // ---- các bước của app, theo đúng thứ tự trong display_resolution_runtime.cpp và display_resolution_win.h ----
  DisplayResolutionInfo Info(const Monitor& monitor) const {
    DisplayResolutionInfo info;
    info.display_key = monitor.key;
    info.current = monitor.shown.size;
    info.modes = kSessionSizes;
    for (const auto& mode : kOwnerModes) info.modes.push_back(mode.size);
    return info;
  }

  bool Restore(Monitor& monitor, const NativeMode& target) {
    const bool restored = late_->Restore(
        monitor.key, Signature(target), Now(), [&] { return monitor.shown == target; },
        [&](bool reset) { return SendBack(monitor, target, reset); });
    ok_ &= Expect(!restored || (monitor.shown == target && monitor.queue.empty()),
                  At() + monitor.key + " counted as restored to " + Text(target) + " while a change was still on its way");
    return restored;
  }

  bool ApplyMode(Monitor& monitor, DisplayResolution size, bool deferred) {
    if (monitor.shown.size == size) {
      late_->Confirm(monitor.key, size);
      return true;
    }
    const NativeMode before = monitor.shown;
    Send(monitor, {size, 60}, false);
    if (!deferred && monitor.shown.size == size) {
      late_->Confirm(monitor.key, size);
      return true;
    }
    if (!deferred) Send(monitor, before, false);
    late_->Sent(monitor.key, size);
    return deferred;
  }

  bool ApplyHost(Monitor& monitor, DisplayResolution size, DisplayResolutionRestoration::Restore* rollback) {
    if (monitor.shown.size == size) {
      late_->Confirm(monitor.key, size);
      return true;
    }
    if (locked_) return false;
    return app_->Apply(
        Info(monitor).CurrentPreference(), size, std::nullopt,
        [&] {
          return DisplayResolutionRestoration::Restore(
              [this, &monitor, before = monitor.shown] { return Restore(monitor, before); });
        },
        [&]() -> std::optional<bool> {
          ok_ &= Expect(disk_.find(monitor.key) != std::string::npos, At() + "changed a display without a record on disk");
          if (ApplyMode(monitor, size, rollback != nullptr)) return true;
          if (late_->Awaits(monitor.key)) return std::nullopt;
          return false;
        },
        rollback);
  }

  struct Pending {
    Monitor* monitor;
    DisplayResolution size;
    NativeMode before;
    int verify_until, undo_until = 0;
    bool abandoned = false;
    DisplayResolutionRestoration::Restore rollback;
  };

  void LiveChange() {
    viewers_ = true;
    RestoreAfterLastViewer();
    ResumeUndo();
    if (pending_) return;  // yêu cầu sau đứng chờ trong hàng đợi
    auto& monitor = monitors_[rng_.Range(0, int(monitors_.size()) - 1)];
    const auto size = rng_.Range(0, 4) == 0 ? monitor.owner.size : kSessionSizes[rng_.Range(0, int(kSessionSizes.size()) - 1)];
    Pending pending{&monitor, size, monitor.shown, now_ + kSettle};
    if (!ApplyHost(monitor, size, &pending.rollback)) return;
    // Viewer này có thể rời đi trong lúc chờ mà viewer khác còn xem.
    pending.abandoned = rng_.Range(0, 5) == 0;
    pending_ = std::move(pending);
  }

  void Verify() {
    auto& pending = *pending_;
    auto& monitor = *pending.monitor;
    if (pending.undo_until) return Undo();
    if (!pending.abandoned && monitor.shown.size == pending.size) {
      late_->Confirm(monitor.key, pending.size);
      if (pending.rollback) app_->Commit(monitor.key);
      parked_.Drop(monitor.key);
      monitor.owed.reset();
      pending_.reset();
      return;
    }
    if (!pending.abandoned && now_ < pending.verify_until) return;
    if (pending.rollback) return Undo();
    pending_.reset();
  }

  void Undo() {
    auto& pending = *pending_;
    auto& monitor = *pending.monitor;
    if (!monitor.owed) monitor.owed = pending.before;
    if (pending.undo_until && !late_->Awaits(monitor.key)) {
      pending_.reset();
      return;
    }
    if (locked_) {
      pending.undo_until = 0;
      parked_.Park(monitor.key, std::move(pending));
      pending_.reset();
      return;
    }
    const bool restored = pending.rollback();
    if (!pending.undo_until) pending.undo_until = now_ + 5000;
    if (!restored && late_->Awaits(monitor.key) && now_ < pending.undo_until) return;
    // Xin về đúng chế độ của chủ máy thì ở lại đó cũng là đúng, dù người xin đã rời đi.
    const bool at_home = pending.size == monitor.owner.size && monitor.shown == monitor.owner;
    ok_ &= Expect(restored && (at_home || monitor.shown == pending.before),
                  At() + monitor.key + " was not put back to " + Text(pending.before) + " for the viewers who stayed");
    monitor.owed.reset();
    pending_.reset();
  }

  void ResumeUndo() {
    if (parked_.Empty() || pending_ || locked_) return;
    for (auto& [key, undo] : parked_.Take()) {
      ok_ &= Expect(undo.monitor->owed.has_value(), At() + key + " was taken back from a viewer who got it meanwhile");
      pending_ = std::move(undo);
      Undo();
    }
  }

  void RestoreAfterLastViewer() {
    if (locked_ || !disconnected_) return;
    disconnected_ = false;
    next_restore_ = now_ + 2000;
    app_->RestoreAll();
  }

  void Tick() {
    if (app_->NeedsRecovery() && now_ >= next_recovery_ && !locked_) {
      next_recovery_ = now_ + 2000;
      std::vector<DisplayResolutionInfo> displays;
      for (const auto& monitor : monitors_) displays.push_back(Info(monitor));
      app_->Recover(displays, [&](const DisplayResolutionChange& change, std::optional<DisplayResolution>) {
        auto& monitor = *std::find_if(monitors_.begin(), monitors_.end(),
                                      [&](const auto& entry) { return entry.key == change.display_key; });
        Send(monitor, monitor.owner, false);  // registry của Windows còn giữ đúng chế độ gốc
        return monitor.shown == monitor.owner;
      });
    }
    RestoreAfterLastViewer();
    if (!viewers_ && !app_->Empty() && now_ >= next_restore_ && !locked_) {
      next_restore_ = now_ + 2000;
      app_->RestoreAll();
    }
    ResumeUndo();
    if (pending_) Verify();
  }

  void LastViewerLeaves() {
    viewers_ = false;
    disconnected_ = true;
    Forget();
    RestoreAfterLastViewer();
  }

  // Mọi màn hình sẽ được trả về chế độ gốc, nên không còn lần đổi nào phải chờ hay quay lui riêng.
  void Forget() {
    pending_.reset();
    parked_.Clear();
    for (auto& monitor : monitors_) monitor.owed.reset();
  }

  void ForcedRestore() {
    if (pending_ || locked_ || !parked_.Empty()) return;
    app_->RestoreAll();
    app_->RestoreAll();
  }

  // Thoát app trả màn hình đúng một lần rồi đi luôn; phần còn lại là của bản ghi trên đĩa và lần chạy sau. Driver
  // làm xong các lệnh đã nhận trước khi lần chạy sau kịp nạp bản ghi đó. Thoát lúc đang khoá thì không trả được gì,
  // chỉ còn trông vào bản ghi như khi bị kill: đó là phần của display_restore_record_test.
  void Restart() {
    locked_ = false;
    app_->RestoreAll();
    while (std::any_of(monitors_.begin(), monitors_.end(), [](const auto& entry) { return !entry.queue.empty(); })) {
      now_ += kTick;
      Land();
    }
    Start();
  }

  // Chế độ đã nhớ được đặt và kiểm ngay, thử lại mỗi 250 ms trong 5 giây.
  void StartupPreference() {
    locked_ = false;
    LastViewerLeaves();
    Wait(6000);
    viewers_ = true;
    auto& monitor = monitors_[rng_.Range(0, int(monitors_.size()) - 1)];
    const auto size = kSessionSizes[rng_.Range(0, int(kSessionSizes.size()) - 1)];
    const int sent_back = monitor.sent_back;
    bool applied = false;
    for (const int end = now_ + 5000; now_ < end && !applied; Wait(250)) applied = ApplyHost(monitor, size, nullptr);
    ok_ &= Expect(applied, At() + monitor.key + " never took the remembered mode");
    ok_ &= Expect(monitor.sent_back == sent_back, At() + monitor.key + " was sent back while its remembered mode was on its way");
  }

  SeededRng rng_;
  uint64_t seed_;
  int now_ = 10000;
  std::vector<Monitor> monitors_;
  std::string disk_;
  std::unique_ptr<RecordedDisplayRestoration> app_;
  std::unique_ptr<LateDisplayModes> late_;
  std::optional<Pending> pending_;
  ParkedUndos<Pending> parked_;
  bool viewers_ = false, disconnected_ = false, locked_ = false, ok_ = true;
  int next_recovery_ = 0, next_restore_ = 0;
};

// Viewer xin lại chế độ đang hiện trong lúc một lần đổi khác còn tới: điều đó không chứng tỏ lần đổi ấy đã xong.
bool Examples() {
  const DisplayResolution before{2560, 1440}, next{1920, 1080};
  LateDisplayModes late;
  late.Sent("sample", next);
  bool ok = Expect(!late.Confirm("sample", before) && late.Awaits("sample"), "the mode from before confirmed a change");
  ok &= Expect(!late.Confirm("other", next) && !late.Awaits("other"), "a change of one display counted for another");
  late.Sent("sample", next);
  ok &= Expect(late.Confirm("sample", next) && !late.Any(), "a change that showed up is still awaited");
  late.Sent("sample", next);
  late.Sent("sample", {1280, 720});
  ok &= Expect(!late.Confirm("sample", {1280, 720}) && late.Any(), "a change was confirmed with another one before it");
  // Hai lần đổi dở dang của cùng một màn hình: chỉ lần đầu biết chế độ trước cả hai.
  ParkedUndos<int> parked;
  parked.Park("sample", 1);
  parked.Park("sample", 2);
  parked.Park("other", 3);
  ok &= Expect(parked.Holds("sample") && parked.Take() == std::map<std::string, int>{{"other", 3}, {"sample", 1}} &&
                   parked.Empty(),
               "a later undo replaced the first one of the same display");
  return ok;
}

}  // namespace

int main() {
  const bool ok = Examples();
  const uint64_t seeds = LongMode() ? 40000 : 4000;
  int failures = 0;
  for (uint64_t seed = 1; seed <= seeds && failures < 5; ++seed) failures += !Host(seed).Run();
  if (!ok || failures) return 1;
  std::cout << "late_display_modes_test passed\n";
  return 0;
}
