#include <algorithm>
#include <array>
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
#include "gui/runtime/matched_displays.h"
#include "gui/runtime/parked_undos.h"
#include "platform/windows/screen_capturer/display_placement.h"
#include "platform/windows/screen_capturer/late_display_modes.h"

// Driver Windows nhận lệnh đổi chế độ rồi mới đổi xong sau đó. Viewer rời đi, hết giờ chờ hoặc thoát app đúng trong
// khoảng ấy thì host vẫn phải về chế độ của chủ nó. Driver ở đây là giả: nó chạy các lệnh đúng thứ tự, trễ một
// khoảng ngẫu nhiên, và như Windows, nó bỏ qua lệnh về đúng chế độ đang hiện nếu lệnh đó không có CDS_RESET. Máy
// cũng có thể khoá màn hình bất cứ lúc nào, và trong lúc khoá thì không đổi được chế độ nào. Mỗi lần một chế độ có
// hiệu lực, Windows dời các màn hình; chủ máy cũng tự xếp lại chúng, và hai việc đó không được lẫn vào nhau.

namespace {

using namespace crossdesk;
using display_keeper_checks::SeededRng;
using Clock = LateDisplayModes::Clock;

constexpr int kTick = 50, kSettle = int(LateDisplayModes::kSettleTime.count());
// Trong lúc còn chờ một lần đổi, app đọc lại màn hình mỗi chừng này, nên biết nó đã tới sau nhiều nhất từng ấy.
constexpr int kNotice = 100;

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
  DisplayPosition place;
  bool held = false;                    // app đang nhớ chỗ của màn hình này
  std::optional<DisplayPosition> moved;  // chỗ chủ máy dời nó tới từ lúc đó
  // Các cửa sổ mà màn hình này đang theo, người xin sau cùng ở cuối, và kích thước trước người đầu tiên.
  std::vector<std::pair<std::function<bool()>, DisplayResolution>> followed;
  DisplayResolution base;
  std::optional<DisplayResolution> picked;  // không theo cửa sổ nào: kích thước được nhận gần nhất
  std::optional<DisplayResolution> set_by_app;  // kích thước của lệnh gần nhất đã có hiệu lực
  std::optional<DisplayResolution> replaced;    // kích thước ngay trước đó
  int chosen_at = 0;                            // lần gần nhất chủ máy tự chọn độ phân giải

  std::optional<DisplayResolution> Wanted() const {
    if (followed.empty()) return picked;
    for (auto window = followed.rbegin(); window != followed.rend(); ++window)
      if (window->first()) return window->second;
    return base;
  }
  std::wstring Device() const { return {key.begin(), key.end()}; }
};

class Host {
 public:
  explicit Host(uint64_t seed) : rng_{seed}, seed_(seed) {
    for (int index = rng_.Range(1, 2); index > 0; --index) {
      Monitor monitor;
      monitor.key = "sample-monitor-" + std::to_string(index);
      monitor.shown = monitor.owner = kOwnerModes[rng_.Range(0, int(kOwnerModes.size()) - 1)];
      monitor.slow = rng_.Range(0, 3) != 0;
      monitor.place = Somewhere();
      monitors_.push_back(std::move(monitor));
    }
    Start();
  }

  bool Run() {
    for (int step = 0; step < 40 && ok_; ++step) {
      switch (rng_.Range(0, 20)) {
        case 0: LastViewerLeaves(); break;
        case 1: Restart(); break;
        case 2: StartupPreference(); break;
        case 3: ForcedRestore(); break;
        case 4: case 5: Wait(rng_.Range(0, 40) * kTick); break;
        case 6: locked_ = true; break;
        case 7: locked_ = false; break;
        case 8: case 9: case 10: ViewerLeaves(); break;
        case 11: case 12: OwnerMoves(); break;
        case 13: case 14: OwnerPicks(); break;
        default: LiveChange(); break;
      }
      Wait(rng_.Range(0, 3) * kTick);
    }
    locked_ = false;
    Wait(8000);
    for (const auto& monitor : monitors_) {
      ok_ &= Expect(!monitor.owed, At() + monitor.key + " was never put back for the viewers who stayed");
      const auto wanted = monitor.Wanted();
      ok_ &= Expect(!wanted || monitor.shown.size == *wanted,
                    At() + monitor.key + " is at " + Text(monitor.shown) + " for the viewers who stayed");
    }
    OwnerMoves();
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
    placements_ = std::make_unique<DisplayPlacements>();
    for (auto& monitor : monitors_) {
      monitor.held = false;
      monitor.moved.reset();
    }
    app_->Load(disk_, [this](const std::string& text) { disk_ = text; return true; });
    Forget();
    for (auto& viewer : viewers_) viewer.connected = false;
    disconnected_ = false;
    next_recovery_ = next_restore_ = now_;
  }

  DisplayPosition Somewhere() { return {rng_.Range(-30, 30) * 64, rng_.Range(-10, 10) * 48}; }

  // Desktop đang hiện, driver không còn lệnh nào dở, và app đã kịp đọc lại màn hình sau lần đổi cuối.
  bool Quiet() const {
    return !locked_ && now_ > std::max(sent_at_ + kSettle, landed_at_) + kNotice &&
           std::all_of(monitors_.begin(), monitors_.end(), [](const auto& entry) { return entry.queue.empty(); });
  }

  // Chủ máy chỉ xếp lại được khi desktop đang hiện. Dời đúng lúc màn hình còn đang đổi dở thì không ai phân biệt được
  // với việc Windows dời, nên ở đây họ đợi mọi lần đổi xong và app đã kịp đọc lại màn hình.
  void OwnerMoves() {
    if (!Quiet()) return;
    auto& monitor = monitors_[rng_.Range(0, int(monitors_.size()) - 1)];
    // Dời đi rồi dời về đúng chỗ app để lại thì cũng không ai phân biệt được, nên mỗi lần họ chọn một chỗ mới.
    auto place = Somewhere();
    place.x += ++owner_moves_;
    monitor.place = place;
    if (monitor.held) monitor.moved = place;
  }

  // Chủ máy tự chọn độ phân giải trong cài đặt của Windows: các viewer phải để yên tới khi có người xin cái khác.
  // Chọn lại đúng kích thước ứng dụng vừa đặt thì không ai biết đó là ý của họ. Trong phiên thì khi mọi người rời đi
  // màn hình vẫn về chế độ trước phiên; ngoài phiên thì lựa chọn này là chế độ mới của họ.
  void OwnerPicks() {
    if (!Quiet()) return;
    // App chưa biết mình trả xong (nó kiểm lại mỗi 2 giây) thì nó còn trả tiếp, nên ở đây họ đợi việc đó xong.
    if (pending_ || !parked_.Empty() || late_->Any() || app_->NeedsRecovery() || (!Watched() && !app_->Empty())) return;
    auto& monitor = monitors_[rng_.Range(0, int(monitors_.size()) - 1)];
    const auto size = rng_.Range(0, 3) == 0 ? kOwnerModes[rng_.Range(0, int(kOwnerModes.size()) - 1)].size
                                            : kSessionSizes[rng_.Range(0, int(kSessionSizes.size()) - 1)];
    if (monitor.shown.size == size || monitor.set_by_app == size || now_ - monitor.chosen_at < 2500) return;
    // Còn một lần trả chưa tổng kết thì kích thước ngay trước nó cũng vậy: lần trả đó có thể chưa hề tới.
    if (monitor.replaced == size && matched_.Abandoned(INT64_MAX)) return;
    monitor.shown = {size, 60};
    monitor.way_back.reset();
    monitor.followed.clear();
    monitor.picked = size;
    monitor.chosen_at = now_;
    if (disk_.find(monitor.key) == std::string::npos) monitor.owner = monitor.shown;
  }

  // ---- driver ----
  // Windows chỉ xếp lại các màn hình khi cỡ của một màn hình đổi.
  void Show(Monitor& monitor, const NativeMode& mode) {
    const auto before = std::exchange(monitor.shown, mode).size;
    monitor.set_by_app = mode.size;
    landed_at_ = now_;
    if (before == mode.size) return;
    monitor.replaced = before;
    for (auto& other : monitors_)
      if (rng_.Range(0, 1)) other.place = Somewhere();
  }

  void Send(Monitor& monitor, const NativeMode& mode, bool reset) {
    monitor.way_back.reset();
    sent_at_ = now_;
    if (!reset && mode == monitor.shown) return;
    if (!monitor.slow && monitor.queue.empty()) return Show(monitor, mode);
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
        Show(monitor, monitor.queue.front().mode);
        monitor.queue.pop_front();
      }
    }
  }

  // ---- các bước của app, theo đúng thứ tự trong display_resolution_runtime.cpp và display_resolution_win.h ----
  DisplayResolutionInfo Info(const Monitor& monitor) const {
    DisplayResolutionInfo info;
    info.display_key = monitor.key;
    info.display_id = int(&monitor - monitors_.data());
    info.current = monitor.shown.size;
    info.refresh_rate = monitor.shown.rate;
    info.modes = kSessionSizes;
    for (const auto& mode : kOwnerModes) info.modes.push_back(mode.size);
    return info;
  }

  DisplayPlacements::Locate Places() const {
    return [this](const std::wstring& device) -> std::optional<DisplayPosition> {
      for (const auto& monitor : monitors_)
        if (monitor.Device() == device) return monitor.place;
      return std::nullopt;
    };
  }

  // Đọc các màn hình: mọi lần đọc đều có thể là lần đầu thấy một chế độ tới trễ.
  std::vector<DisplayResolutionInfo> Read() {
    std::vector<DisplayResolutionInfo> displays;
    for (const auto& monitor : monitors_) displays.push_back(Info(monitor));
    bool landed = false;
    for (const auto& display : displays) landed |= late_->Confirm(display.display_key, display.current, Now());
    if (landed && !late_->Any()) placements_->Settle(Places());
    return displays;
  }

  template <typename Change>
  bool Around(Change change) {
    return placements_->Around(Places(), [&] {
      for (const auto& monitor : monitors_)
        ok_ &= Expect(placements_->ChosenByOwner(monitor.Device()) == monitor.moved,
                      At() + monitor.key + (monitor.moved ? " forgot where its owner put it"
                                                          : " took a shift by Windows for a wish of its owner"));
      return change();
    }, [this] { return late_->Any(); });
  }

  DisplayResolutionRestoration::Restore Capture(Monitor& monitor) {
    const bool baseline = placements_->Hold(monitor.Device(), monitor.place);
    monitor.held = true;
    return [this, &monitor, baseline, before = monitor.shown] {
      const bool restored = Around([&] { return Restore(monitor, before); });
      if (!restored || !baseline) return restored;
      placements_->Release(monitor.Device());
      monitor.held = false;
      monitor.moved.reset();
      return true;
    };
  }

  bool Restore(Monitor& monitor, const NativeMode& target) {
    const bool restored = late_->Restore(
        monitor.key, Signature(target), Now(), [&] { return monitor.shown == target; },
        [&](bool reset) { return SendBack(monitor, target, reset); });
    const bool settled = std::all_of(monitor.queue.begin(), monitor.queue.end(),
                                     [&](const auto& command) { return command.mode == target; });
    ok_ &= Expect(!restored || (monitor.shown == target && settled),
                  At() + monitor.key + " counted as restored to " + Text(target) + " while a change was still on its way");
    return restored;
  }

  bool ApplyMode(Monitor& monitor, DisplayResolution size, bool deferred) {
    const NativeMode before = monitor.shown;
    const bool in_flight = late_->Awaits(monitor.key);
    // Đặt lại đúng chế độ đang hiện thì giữ nguyên tần số quét của nó.
    if (before.size == size) Send(monitor, before, true);
    else Send(monitor, {size, 60}, false);
    const bool seen = !deferred && monitor.shown.size == size;
    if (!deferred && !seen) Send(monitor, before, false);
    if (!seen || in_flight) late_->Sent(monitor.key, size, Now());
    return deferred || seen;
  }

  bool ApplyHost(Monitor& monitor, DisplayResolution size, DisplayResolutionRestoration::Restore* rollback) {
    Read();
    if (monitor.shown.size == size && !late_->Awaits(monitor.key)) return true;
    if (locked_) return false;
    return app_->Apply(
        Info(monitor).CurrentPreference(), size, std::nullopt,
        [&] { return Capture(monitor); },
        [&]() -> std::optional<bool> {
          ok_ &= Expect(disk_.find(monitor.key) != std::string::npos, At() + "changed a display without a record on disk");
          if (Around([&] { return ApplyMode(monitor, size, rollback != nullptr); })) return true;
          if (late_->Awaits(monitor.key)) return std::nullopt;
          return false;
        },
        rollback);
  }

  struct Viewer {
    bool connected = false;
    int connection = 0;
  };

  struct Pending {
    Monitor* monitor;
    DisplayResolution size;
    NativeMode before;
    Viewer* viewer;
    bool fits;  // theo cửa sổ của viewer, không phải chọn trong menu
    std::vector<DisplayResolutionInfo> displays;
    int verify_until, undo_until = 0;
    bool abandoned = false;
    DisplayResolutionRestoration::Restore rollback;
  };

  bool Watched() const {
    return std::any_of(viewers_.begin(), viewers_.end(), [](const auto& viewer) { return viewer.connected; });
  }

  Viewer& Connect() {
    auto& viewer = viewers_[rng_.Range(0, int(viewers_.size()) - 1)];
    if (!std::exchange(viewer.connected, true)) ++viewer.connection;
    return viewer;
  }

  void LiveChange() {
    auto& viewer = Connect();
    RestoreAfterLastViewer();
    ResumeUndo();
    if (pending_) return;  // yêu cầu sau đứng chờ trong hàng đợi
    ReturnMatched();
    auto& monitor = monitors_[rng_.Range(0, int(monitors_.size()) - 1)];
    const auto size = rng_.Range(0, 4) == 0 ? monitor.owner.size : kSessionSizes[rng_.Range(0, int(kSessionSizes.size()) - 1)];
    Pending pending{&monitor, size, monitor.shown, &viewer, rng_.Range(0, 2) != 0, Read(), now_ + kSettle + kNotice};
    if (!ApplyHost(monitor, size, &pending.rollback)) return;
    pending_ = std::move(pending);
  }

  // Một viewer rời đi trong khi viewer khác còn xem, có thể đúng lúc lần đổi của chính nó còn chờ kiểm.
  void ViewerLeaves() {
    auto& viewer = viewers_[rng_.Range(0, int(viewers_.size()) - 1)];
    if (!viewer.connected || (pending_ && pending_->viewer == &viewer && !pending_->fits)) return;
    viewer.connected = false;
    if (!Watched()) return LastViewerLeaves();
    if (pending_ && pending_->viewer == &viewer) pending_->abandoned = true;
  }

  // Chế độ của yêu cầu này đã hiện ra: nhớ màn hình đang theo cửa sổ của ai.
  void Remember(const Pending& pending) {
    auto& monitor = *pending.monitor;
    const auto parked = parked_.Drop(monitor.key);
    const auto& before = parked ? *parked : pending;
    // Còn nợ một lần quay lui thì chế độ phải trả về là chế độ của lần đó, không phải cái đang hiện lúc xin.
    const auto base = std::exchange(monitor.owed, std::nullopt).value_or(pending.before);
    if (!pending.fits) return Fix(monitor, pending.size);
    const std::function<bool()> present = [viewer = pending.viewer, connection = pending.viewer->connection] {
      return viewer->connected && viewer->connection == connection;
    };
    matched_.Claim(std::to_string(pending.viewer - viewers_.data()), present, monitor.key, before.displays, Read());
    if (monitor.followed.empty()) monitor.base = base.size;
    monitor.followed.push_back({present, pending.size});
  }

  void Fix(Monitor& monitor, DisplayResolution size) {
    matched_.Fix(monitor.key);
    monitor.followed.clear();
    monitor.picked = size;
  }

  void ReturnMatched() {
    if (pending_ || !parked_.Empty() || !matched_.Abandoned(now_) || locked_) return;
    matched_.Return(now_, [&] { return Read(); }, [&](const DisplayResolutionChange& change, const auto&) {
      return ApplyHost(monitors_[change.display_id], change.resolution, nullptr);
    });
  }

  void Verify() {
    auto& pending = *pending_;
    auto& monitor = *pending.monitor;
    if (pending.undo_until) return Undo();
    Read();
    if (!pending.abandoned && monitor.shown.size == pending.size && !late_->Awaits(monitor.key)) {
      if (pending.rollback) app_->Commit(monitor.key);
      Remember(pending);
      pending_.reset();
      return;
    }
    if (!pending.abandoned && now_ < pending.verify_until) return;
    if (pending.rollback) return Undo();
    // Không có đường lui là vì người vừa rời đi đã xin đúng chế độ của chủ máy: màn hình ở lại đó.
    if (pending.abandoned && !(pending.before.size == pending.size)) {
      monitor.followed.clear();
      monitor.picked = pending.size;
    }
    pending_.reset();
  }

  void Undo() {
    auto& pending = *pending_;
    auto& monitor = *pending.monitor;
    if (!monitor.owed) monitor.owed = pending.before;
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
    // Viewer mới có thể đã được nhận đúng chế độ còn lại từ phiên trước, ngay trước khi nó được trả.
    for (auto& monitor : monitors_) {
      monitor.picked.reset();
      monitor.followed.clear();
    }
  }

  void Tick() {
    if (late_->Any() && now_ >= next_read_) {
      next_read_ = now_ + kNotice;
      Read();
    }
    if (app_->NeedsRecovery() && now_ >= next_recovery_ && !locked_) {
      next_recovery_ = now_ + 2000;
      app_->Recover(Read(), [&](const DisplayResolutionChange& change, std::optional<DisplayResolution>) {
        auto& monitor = monitors_[change.display_id];
        return Around([&] {
          Send(monitor, monitor.owner, false);  // registry của Windows còn giữ đúng chế độ gốc
          return monitor.shown == monitor.owner;
        });
      });
    }
    RestoreAfterLastViewer();
    if (!Watched() && !app_->Empty() && now_ >= next_restore_ && !locked_) {
      next_restore_ = now_ + 2000;
      app_->RestoreAll();
    }
    ResumeUndo();
    ReturnMatched();
    if (pending_) Verify();
  }

  void LastViewerLeaves() {
    for (auto& viewer : viewers_) viewer.connected = false;
    disconnected_ = true;
    Forget();
    RestoreAfterLastViewer();
  }

  // Mọi màn hình sẽ được trả về chế độ gốc, nên không còn lần đổi nào phải chờ hay quay lui riêng.
  void Forget() {
    pending_.reset();
    parked_.Clear();
    matched_.Clear();
    for (auto& monitor : monitors_) {
      monitor.owed.reset();
      monitor.picked.reset();
      monitor.followed.clear();
    }
  }

  void ForcedRestore() {
    if (Watched() || locked_) return;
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
    Connect();
    auto& monitor = monitors_[rng_.Range(0, int(monitors_.size()) - 1)];
    const auto size = kSessionSizes[rng_.Range(0, int(kSessionSizes.size()) - 1)];
    const int sent_back = monitor.sent_back;
    bool applied = false;
    for (const int end = now_ + 5000; now_ < end && !applied; Wait(250)) applied = ApplyHost(monitor, size, nullptr);
    ok_ &= Expect(applied, At() + monitor.key + " never took the remembered mode");
    Fix(monitor, size);
    ok_ &= Expect(monitor.sent_back == sent_back, At() + monitor.key + " was sent back while its remembered mode was on its way");
  }

  SeededRng rng_;
  uint64_t seed_;
  int now_ = 10000;
  std::vector<Monitor> monitors_;
  std::string disk_;
  std::unique_ptr<RecordedDisplayRestoration> app_;
  std::unique_ptr<LateDisplayModes> late_;
  std::unique_ptr<DisplayPlacements> placements_;
  std::array<Viewer, 3> viewers_;
  MatchedDisplays matched_;
  std::optional<Pending> pending_;
  ParkedUndos<Pending> parked_;
  bool disconnected_ = false, locked_ = false, ok_ = true;
  int next_recovery_ = 0, next_restore_ = 0, next_read_ = 0, sent_at_ = 0, landed_at_ = 0, owner_moves_ = 0;
};

bool Examples() {
  using namespace std::chrono_literals;
  const DisplayResolution before{2560, 1440}, next{1920, 1080}, other{1280, 720};
  const LateDisplayModes::Clock::time_point start{1h};
  LateDisplayModes late;
  late.Sent("sample", next, start);
  bool ok = Expect(!late.Confirm("sample", before, start + 10s) && late.Awaits("sample"),
                   "a change that hangs was taken as done");
  ok &= Expect(late.Confirm("sample", before, start + 30s) && !late.Any(), "a change the driver dropped is awaited forever");
  ok &= Expect(!late.Confirm("other", next, start) && !late.Awaits("other"), "a change of one display counted for another");
  late.Sent("sample", next, start);
  ok &= Expect(late.Confirm("sample", next, start) && !late.Any(), "a change that showed up is still awaited");
  late.Sent("sample", next, start);
  late.Sent("sample", other, start + 1s);
  ok &= Expect(!late.Confirm("sample", other, start + 2s) && late.Any(), "a change was confirmed with another one before it");
  ok &= Expect(late.Confirm("sample", other, start + 3s) && !late.Any(), "overlapping changes are awaited forever");
  // Hai lần đổi dở dang của cùng một màn hình: chỉ lần đầu biết chế độ trước cả hai.
  ParkedUndos<int> parked;
  parked.Park("sample", 1);
  parked.Park("sample", 2);
  parked.Park("other", 3);
  ok &= Expect(parked.Holds("sample") && parked.Take() == std::map<std::string, int>{{"other", 3}, {"sample", 1}} &&
                   parked.Empty(),
               "a later undo replaced the first one of the same display");
  parked.Park("sample", 4);
  ok &= Expect(parked.Drop("sample") == 4 && !parked.Drop("sample") && parked.Empty(),
               "a dropped undo did not tell which mode the display had before it");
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
