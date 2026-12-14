#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "display_keeper_checks.h"
#include "gui/runtime/display_resolution_state.h"
#include "gui/runtime/match_screen.h"
#include "gui/runtime/matched_displays.h"
#include "gui/runtime/test_release_smoke_displays.h"

// "Match my screen". Phần đầu: chọn chế độ, kiểm bằng ví dụ đặt tay và bằng thuộc tính trên hàng nghìn cặp
// cửa sổ viewer và danh sách chế độ. Phần sau: mô phỏng nhiều viewer, một host và người ngồi ở host theo
// seed. Viewer chạy đúng Matcher và DisplayResolutionState của ứng dụng, host chạy đúng MatchedDisplays; nửa số
// seed là host bản cũ, chỉ biết làm đúng điều được xin.

namespace {

using namespace crossdesk::match_screen;
using crossdesk::DisplayResolution;
using crossdesk::DisplayResolutionChange;
using crossdesk::DisplayResolutionInfo;
using crossdesk::DisplayResolutionReason;
using crossdesk::DisplayResolutionState;
using crossdesk::MatchedDisplays;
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

// Danh sách của một màn hình 16:9 thường gặp trên Windows.
const std::vector<DisplayResolution> kDesktopModes{
    {3840, 2160}, {2560, 1600}, {2560, 1440}, {1920, 1200}, {1920, 1080}, {1680, 1050}, {1600, 900}, {1440, 900},
    {1366, 768},  {1280, 1024}, {1280, 800},  {1280, 720},  {1024, 768},  {800, 600},   {640, 480}};
// Màn hình Retina 14 inch: kích thước theo điểm, mật độ 2x.
const std::vector<DisplayResolution> kRetinaModes{{1800, 1169}, {1512, 982}, {1352, 878}, {1147, 745}, {1024, 665}};

DisplayResolutionInfo Display(std::vector<DisplayResolution> modes, DisplayResolution current, int density = 0) {
  DisplayResolutionInfo info;
  info.display_key = "sample-display";
  info.current = current;
  info.modes = std::move(modes);
  if (density) info.pixel_size = DisplayResolution{current.width * density, current.height * density};
  return info;
}

bool Chooses(const DisplayResolutionInfo& display, Area area, DisplayResolution expected, const std::string& what) {
  const auto mode = Choose(display, area);
  return Expect(mode && *mode == expected, what + ": chose " + (mode ? Text(*mode) : "nothing") + ", expected " +
                                               Text(expected));
}

bool ChooserExamples() {
  bool ok = true;
  const auto desktop = Display(kDesktopModes, {3840, 2160});
  ok &= Chooses(desktop, {1920, 1080, 1}, {1920, 1080}, "full screen on a 1080p viewer");
  ok &= Chooses(desktop, {1920, 1200, 1}, {1920, 1200}, "full screen on a 16:10 viewer");
  ok &= Chooses(desktop, {1280, 1024, 1}, {1280, 1024}, "full screen on a 5:4 viewer");
  ok &= Chooses(desktop, {2560, 1440, 1}, {2560, 1440}, "full screen on a 1440p viewer");
  // Viewer Retina: thêm chỗ làm việc tới 4/3, không lấy nguyên pixel vật lý (chữ của host 1x sẽ bé bằng nửa).
  ok &= Chooses(desktop, {2560, 1440, 2}, {1600, 900}, "Retina viewer with 1280x720 points, 1x host");
  const auto retina = Display(kRetinaModes, {1512, 982}, 2);
  ok &= Chooses(retina, {3600, 2338, 2}, {1800, 1169}, "Retina host and Retina viewer count in points");
  ok &= Chooses(retina, {1800, 1169, 1}, {1800, 1169}, "1x viewer of a Retina host counts in points too");
  // Cửa sổ nhỏ không kéo host xuống một desktop không dùng được.
  ok &= Chooses(desktop, {640, 360, 1}, {1280, 720}, "small window");
  ok &= Chooses(Display({{800, 600}, {640, 480}}, {640, 480}), {1920, 1080, 1}, {800, 600}, "host with tiny modes only");
  // Đổi chế độ chỉ vì hơn kém vài pixel thì không đáng.
  ok &= Chooses(Display(kDesktopModes, {1366, 768}), {1360, 765, 1}, {1366, 768}, "current mode that fits already");
  auto twins = kDesktopModes;
  twins.push_back({1360, 768});
  ok &= Chooses(Display(twins, {1366, 768}), {1360, 768, 1}, {1366, 768}, "current mode that is six pixels off");
  ok &= Chooses(Display(twins, {1440, 900}), {1360, 768, 1}, {1360, 768}, "current mode of another shape");
  ok &= Expect(!Choose(Display({}, {1920, 1080}), {1920, 1080, 1}), "invented a mode for a host that offers none");
  ok &= Expect(!Choose(desktop, {0, 0, 1}), "chose a mode for a window without an area");
  return ok;
}

// Độ lệch tính theo định nghĩa khác với mã thật: tỉ lệ phần hình bị viền đen, rồi tỉ lệ co giãn.
double Bars(const DisplayResolution& mode, const Area& area) {
  const double a = double(mode.width) / mode.height, b = double(area.width) / area.height;
  return 1.0 - std::min(a / b, b / a);
}

bool ChooserProperties(uint64_t seed) {
  SeededRng rng{seed};
  const int density = rng.Range(0, 2);
  std::vector<DisplayResolution> modes;
  if (rng.Range(0, 3) == 0) {
    modes = rng.Range(0, 1) ? kDesktopModes : kRetinaModes;
  } else {
    for (int count = rng.Range(1, 40); count > 0; --count)
      modes.push_back({rng.Range(320, 5120), rng.Range(240, 2880)});
  }
  const double scales[] = {1, 1.25, 1.5, 1.75, 2, 3};
  const Area area{rng.Range(1, 5120), rng.Range(1, 2880), scales[rng.Range(0, 5)]};
  auto display = Display(modes, modes[rng.Range(0, int(modes.size()) - 1)], density);
  const auto chosen = Choose(display, area);
  const std::string at = "seed " + std::to_string(seed) + ": ";
  if (!Expect(chosen && std::find(modes.begin(), modes.end(), *chosen) != modes.end(),
              at + "chose a mode the host does not offer"))
    return false;
  const auto usable = [](const DisplayResolution& mode) { return Usable(mode.width, mode.height); };
  bool ok = Expect(usable(*chosen) || std::none_of(modes.begin(), modes.end(), usable),
                   at + "chose the unusable desktop " + Text(*chosen));
  // Không chế độ dùng được nào vừa khớp hình dạng hơn hẳn, vừa khớp kích thước hơn.
  const auto ideal = Ideal(area, HostDensity(display));
  const auto size_gap = [&](const DisplayResolution& mode) {
    return std::abs(std::log(double(mode.width) * mode.height / (ideal.first * ideal.second)));
  };
  for (const auto& mode : modes)
    if (usable(mode) || !usable(*chosen))
      ok &= Expect(Bars(mode, area) + 0.05 >= Bars(*chosen, area) || size_gap(mode) + 0.01 >= size_gap(*chosen),
                   at + "left " + Text(mode) + " for the worse " + Text(*chosen));
  // Đã đổi rồi thì hỏi lại vẫn ra chế độ đó, kể cả khi mật độ điểm ảnh giữ nguyên.
  auto after = Display(modes, *chosen, density);
  const auto again = Choose(after, area);
  return Expect(again && *again == *chosen, at + "does not settle: " + Text(*chosen) + " then " +
                                                (again ? Text(*again) : "nothing")) && ok;
}

constexpr int64_t kTick = 20;

struct Viewer {
  bool enabled = false, connected = false, visible = true, control = true;
  bool open = true;  // DeskHub vẫn giữ kết nối sau khi cửa sổ phiên đóng
  int display = 0;
  Area area{1920, 1080, 1};
  Matcher matcher;
  DisplayResolutionState state;  // bản sao danh sách màn hình mà viewer biết, đến sau host một độ trễ
  int connection = 0;            // tăng mỗi lần mất kết nối: yêu cầu của lần kết nối trước không còn giá trị
  int64_t latency = 50, info_at = -1, answer_at = -1;
  // Đích mà viewer này nhắm tới lần gần nhất, và số lần nó còn được xin cho đích đó.
  bool aimed = false, was_enabled = false;
  int aimed_display = 0, allowance = 0, followed = -1;
  bool passive = false;  // đích đó là màn hình tab tự đi theo, người dùng chưa chọn và chưa có yêu cầu nào
  Area aimed_area;
  int64_t aimed_at = 0;

  bool Matching() const { return enabled && open; }
  Area Shown() const { return visible && open ? area : Area{}; }
};

class World {
 public:
  World(uint64_t seed, int viewers) : rng_{seed}, seed_(seed), viewers_(viewers) {
    const int count = rng_.Range(1, 3);
    for (int index = 0; index < count; ++index) {
      const bool retina = rng_.Range(0, 2) == 0;
      const auto& modes = retina ? kRetinaModes : kDesktopModes;
      auto display = Display(modes, modes[rng_.Range(0, int(modes.size()) - 1)], retina ? 2 : 0);
      display.display_id = index;
      display.display_key = "sample-" + std::to_string(index);
      host_.push_back(display);
      wanted_.push_back(display.current);
    }
    for (auto& viewer : viewers_) viewer.latency = rng_.Range(1, 400);
    tracks_ = rng_.Range(0, 1) == 1;
  }

  // Một viewer, không ai khác đụng vào host, host có lúc từ chối: yên rồi thì host ở đúng chế độ vừa nhất,
  // và tắt công tắc hay đóng cửa sổ phiên thì mọi màn hình về chế độ cũ.
  bool RunAlone() {
    auto& viewer = viewers_[0];
    viewer.connected = true;
    for (int step = 0; step < 25 && ok_; ++step) {
      RandomViewerEvent(viewer);
      refuse_ = rng_.Range(0, 4) == 0;
      Advance(rng_.Range(0, 2500));
    }
    refuse_ = false;
    Advance(1000);
    viewer.visible = viewer.connected = viewer.open = viewer.enabled = viewer.control = true;
    // Yêu cầu cuối có thể đã bị từ chối, và viewer chỉ xin lại khi đích của nó đổi.
    viewer.area = {rng_.Range(200, 3840), rng_.Range(150, 2160), 1.0};
    Advance(4000);
    const auto& display = host_[viewer.display];
    const auto best = Choose(display, viewer.area);
    ok_ &= Expect(best && *best == display.current, At() + "settled on " + Text(display.current) + ", best is " +
                                                        (best ? Text(*best) : "nothing"));
    (rng_.Range(0, 1) ? viewer.enabled : viewer.open) = false;
    viewer.visible = rng_.Range(0, 1) == 0;
    viewer.control = rng_.Range(0, 1) == 0;  // phiên vừa chuyển sang chỉ xem vẫn phải trả lại thứ nó đã đổi
    Advance(kReturned);
    ExpectWanted("the session window stopped matching");
    return ok_;
  }

  // Viewer 0 chỉ xem từ đầu tới cuối, các viewer khác bật công tắc, đổi ý, rồi rời đi theo đủ cách. Host mới phải
  // trả màn hình dù viewer 0 còn đó, không động tới màn hình của viewer còn dùng hay của người ngồi ở host.
  bool RunDepartures() {
    tracks_ = true;
    for (auto& viewer : viewers_) viewer.connected = true;
    for (int step = 0; step < 25 && ok_; ++step) {
      RandomViewerEvent(viewers_[rng_.Range(1, int(viewers_.size()) - 1)]);
      refuse_ = rng_.Range(0, 4) == 0;
      Advance(rng_.Range(0, 2500));
    }
    refuse_ = false;
    Advance(1000);
    auto& last = viewers_.back();
    last.visible = last.connected = last.open = last.enabled = last.control = true;
    last.area = {rng_.Range(200, 3840), rng_.Range(150, 2160), 1.0};
    Pick(last, last.display);
    Advance(4000);
    const int used = last.display;
    const auto mode = host_[used].current;
    for (std::size_t index = 1; index + 1 < viewers_.size(); ++index) Leave(viewers_[index]);
    Advance(kReturned);
    ok_ &= Expect(host_[used].current == mode,
                  At() + "moved the display of a viewer that still uses it to " + Text(host_[used].current));
    const bool person = rng_.Range(0, 1) == 1;
    if (person) {
      const auto chosen = host_[used].modes[rng_.Range(0, int(host_[used].modes.size()) - 1)];
      const bool faster = rng_.Range(0, 1) == 1;  // chỉ đổi mỗi tần số quét thì cũng là đã chọn
      if (!(chosen == mode) || faster) wanted_[used] = chosen;
      SetMode(host_[used], chosen);
      if (faster) host_[used].refresh_rate += 60;
      Publish();
      Advance(2000);
    }
    Leave(last);
    Advance(kReturned);
    ExpectWanted(person ? "the person at the host chose a mode" : "the last matching viewer left");
    return ok_;
  }

  // Nhiều viewer, người ngồi ở host cũng đổi chế độ, host có lúc từ chối. Không ai được giành màn hình:
  // số lần xin của mỗi viewer không vượt số lần đích của chính nó đổi.
  bool RunCrowd() {
    for (auto& viewer : viewers_) viewer.connected = true;
    for (int step = 0; step < 40 && ok_; ++step) {
      if (rng_.Range(0, 3) == 0) {
        auto& display = host_[rng_.Range(0, int(host_.size()) - 1)];
        display.current = display.modes[rng_.Range(0, int(display.modes.size()) - 1)];
        if (display.pixel_size) display.pixel_size = {display.current.width * 2, display.current.height * 2};
        Publish();
      } else {
        auto& viewer = viewers_[rng_.Range(0, int(viewers_.size()) - 1)];
        if (rng_.Range(0, 5) == 0 && viewer.open) {
          // Viewer khác chọn màn hình khác cho luồng chung của host: tab của viewer này tự đi theo.
          viewer.display = viewer.followed = rng_.Range(0, int(host_.size()) - 1);
          viewer.matcher.Follow(viewer.display);
        } else {
          RandomViewerEvent(viewer);
        }
      }
      refuse_ = rng_.Range(0, 9) == 0;
      Advance(rng_.Range(0, 2500));
    }
    refuse_ = false;
    Advance(kReturned);
    const auto settled = changes_;
    Advance(60000);
    return Expect(settled == changes_, At() + "viewers keep changing the host's display") && ok_;
  }

 private:
  // Đủ cho mọi màn hình được trả, kể cả khi hệ điều hành từ chối vài lần.
  static constexpr int64_t kReturned = 15000;

  std::string At() const { return "seed " + std::to_string(seed_) + " at " + std::to_string(now_) + " ms: "; }

  void ExpectWanted(const std::string& after) {
    for (std::size_t index = 0; index < host_.size(); ++index)
      ok_ &= Expect(host_[index].current == wanted_[index],
                    At() + "left display " + std::to_string(index) + " at " + Text(host_[index].current) +
                        " instead of " + Text(wanted_[index]) + " after " + after);
  }

  // Thôi dùng màn hình theo một trong ba cách: tắt công tắc, đóng cửa sổ phiên, mất kết nối.
  void Leave(Viewer& viewer) {
    switch (rng_.Range(0, 2)) {
      case 0: viewer.enabled = false; return;
      case 1: viewer.open = false; return;
      default: Disconnect(viewer); return;
    }
  }

  // Người cuối cùng rời đi thì host tự trả chế độ gốc.
  void Disconnect(Viewer& viewer) {
    viewer.connected = false;
    ++viewer.connection;
    viewer.state = {};
    viewer.info_at = viewer.answer_at = -1;
    if (std::any_of(viewers_.begin(), viewers_.end(), [](const auto& other) { return other.connected; })) return;
    matched_.Clear();
    for (std::size_t index = 0; index < host_.size(); ++index) SetMode(host_[index], wanted_[index]);
  }

  // Số lần được xin, đếm độc lập với mã thật: mỗi đích mới một lần, và mỗi lần tắt thì mỗi màn hình một lần.
  void Aim(Viewer& viewer) {
    const bool matching = viewer.Matching();
    if (!matching || viewer.state.displays.empty()) {
      if (matching) viewer.allowance = 0;
      else if (viewer.was_enabled) viewer.allowance = int(host_.size());
      viewer.was_enabled = matching;
      viewer.aimed = viewer.passive = false;
      viewer.followed = -1;
      return;
    }
    viewer.was_enabled = true;
    if (!viewer.visible || !viewer.control) return;
    const bool resized = !viewer.aimed || !(viewer.aimed_area == viewer.area);
    // Tab tự đi theo viewer khác thì không được thêm lần xin nào.
    const bool passive = !resized && viewer.followed == viewer.display;
    viewer.followed = -1;
    if (!resized && viewer.aimed_display == viewer.display) return;
    viewer.aimed = true;
    viewer.aimed_display = viewer.display;
    viewer.aimed_area = viewer.area;
    viewer.aimed_at = now_;
    viewer.passive = passive;
    if (!passive) viewer.allowance = 1;
  }

  // Người dùng bấm một tab, có khi đúng tab đang chọn. Chỉ được thêm lần xin nếu tab đó do viewer khác kéo tới.
  void Pick(Viewer& viewer, int display) {
    viewer.display = display;
    viewer.matcher.Pick();
    viewer.followed = -1;
    if (viewer.passive) viewer.allowance = 1;
    viewer.passive = false;
  }

  void RandomViewerEvent(Viewer& viewer) {
    switch (rng_.Range(0, 8)) {
      case 0: case 1:
        viewer.area = {rng_.Range(200, 3840), rng_.Range(150, 2160), rng_.Range(0, 1) ? 1.0 : 2.0};
        // Hai người có cùng loại màn hình là chuyện thường, nên cửa sổ trùng cỡ phải hay gặp.
        if (rng_.Range(0, 1)) viewer.area = viewers_[rng_.Range(0, int(viewers_.size()) - 1)].area;
        return;
      case 2:  // kéo mép cửa sổ
        for (int moves = rng_.Range(2, 30); moves > 0; --moves) {
          viewer.area.width = std::max(200, viewer.area.width + rng_.Range(-40, 40));
          Advance(rng_.Range(1, 60));
        }
        return;
      case 3:
        Pick(viewer, rng_.Range(0, int(host_.size()) - 1));
        return;
      case 4: viewer.enabled = !viewer.enabled; return;
      case 5: viewer.visible = !viewer.visible; return;
      case 6: viewer.open = !viewer.open; return;
      case 7: viewer.control = !viewer.control; return;
      default:
        Disconnect(viewer);
        Advance(rng_.Range(20, 1500));
        viewer.connected = true;
        viewer.info_at = now_ + viewer.latency;
        return;
    }
  }

  // Đổi kích thước thì hệ điều hành tự chọn tần số quét, và không phải lần nào cũng chọn như nhau.
  void SetMode(DisplayResolutionInfo& display, DisplayResolution mode) {
    if (!(display.current == mode)) display.refresh_rate = 60 * rng_.Range(1, 2);
    display.current = mode;
    if (display.pixel_size) display.pixel_size = {mode.width * 2, mode.height * 2};
  }

  void Publish() {
    for (auto& viewer : viewers_)
      if (viewer.connected && viewer.info_at < 0) viewer.info_at = now_ + viewer.latency;
  }

  void Advance(int64_t duration) {
    for (const int64_t end = now_ + duration; now_ < end && ok_; now_ += kTick) {
      ReturnMatched();
      for (auto& viewer : viewers_) Tick(viewer);
    }
  }

  // Hệ điều hành có lúc từ chối trả, nhưng không quá bốn lần liền cho một màn hình.
  void ReturnMatched() {
    if (!matched_.Abandoned(now_)) return;
    changes_ += matched_.Return(now_, [&] { return host_; }, [&](const DisplayResolutionChange& change, const auto&) {
      if (rng_.Range(0, 2) == 0 && refused_[change.display_key]++ < 4) return false;
      refused_.erase(change.display_key);
      SetMode(host_[change.display_id], change.resolution);
      Publish();
      return true;
    });
  }

  // Host xử lý một yêu cầu. Chỉ host mới nhắc lại lý do.
  DisplayResolutionChange Answer(Viewer& viewer) {
    auto change = viewer.state.requested;
    const bool release = tracks_ && change.reason == DisplayResolutionReason::kRelease;
    change.accepted = release || !refuse_;
    if (!change.accepted) return change;
    const auto id = std::to_string(&viewer - viewers_.data());
    if (release) {
      matched_.Release(id, change.display_key);
      ReturnMatched();
      return change;
    }
    const auto before = host_;
    changes_ += !(host_[change.display_id].current == change.resolution);
    SetMode(host_[change.display_id], change.resolution);
    if (tracks_)
      matched_.Claim(id, [&viewer, connection = viewer.connection] {
        return viewer.connected && viewer.connection == connection;
      }, change.display_key, before, host_);
    else
      change.reason = DisplayResolutionReason::kPicked;
    return change;
  }

  void Tick(Viewer& viewer) {
    if (!viewer.connected) return;
    auto& state = viewer.state;
    if (state.displays.empty() && viewer.info_at < 0) viewer.info_at = now_ + viewer.latency;
    if (viewer.info_at >= 0 && now_ >= viewer.info_at) {
      state.displays = host_;
      viewer.info_at = -1;
    }
    if (state.pending && now_ >= viewer.answer_at) {
      const auto answer = Answer(viewer);
      state.Complete(answer, host_);
      ok_ &= Expect(!state.pending && state.failed != answer.accepted, At() + "misread the answer of the host");
      Publish();
    }
    Aim(viewer);
    const auto change = viewer.matcher.Observe({viewer.Matching(), true, state.pending, viewer.display, viewer.Shown(),
                                                viewer.control, state.host_tracks_viewers}, state.displays, now_);
    if (!change) return;
    ok_ &= Expect(!viewer.Matching() || (viewer.visible && viewer.control), At() + "asked while it must wait");
    ok_ &= Expect(SupportsDisplayResolution(host_[change->display_id], *change), At() + "asked for a mode not offered");
    ok_ &= Expect(--viewer.allowance >= 0, At() + "asked although nothing changed on its own side");
    viewer.passive = false;
    if (viewer.Matching()) {
      ok_ &= Expect(change->display_id == viewer.display, At() + "changed a display that is not on screen");
      ok_ &= Expect(now_ - viewer.aimed_at >= Matcher::kSettleMs, At() + "asked while the window still moves");
    }
    ok_ &= Expect(state.Begin(*change, uint64_t(now_)), At() + "asked for something that cannot be sent");
    viewer.answer_at = now_ + viewer.latency;
  }

  SeededRng rng_;
  uint64_t seed_;
  std::vector<Viewer> viewers_;
  std::vector<DisplayResolutionInfo> host_;
  std::vector<DisplayResolution> wanted_;
  int64_t now_ = 1000;
  int changes_ = 0;
  bool refuse_ = false, ok_ = true;
  bool tracks_ = false;  // host mới: nhớ viewer nào đang giữ màn hình nào
  MatchedDisplays matched_;
  std::map<std::string, int> refused_;
};

// Các ca mà mô phỏng chỉ chạm tới ngẫu nhiên.
bool MatcherExamples() {
  bool ok = true;
  std::vector<DisplayResolutionInfo> displays{Display(kDesktopModes, {3840, 2160})};
  const auto run = [&](Matcher& matcher, Session session, int64_t from, int64_t to) {
    std::optional<DisplayResolutionChange> result;
    for (int64_t now = from; now < to && !result; now += kTick) result = matcher.Observe(session, displays, now);
    return result;
  };
  const Session on{true, true, false, 0, {1920, 1080, 1}}, off{false, true, false, 0, {1920, 1080, 1}};
  {
    Matcher matcher;
    ok &= Expect(!run(matcher, off, 0, 5000), "asked the host while the switch is off");
    const auto change = run(matcher, on, 5000, 9000);
    ok &= Expect(change && change->resolution == DisplayResolution{1920, 1080}, "did not match a 1080p viewer");
    // Host từ chối: không xin lại mãi.
    ok &= Expect(!run(matcher, on, 9000, 60000), "asked again after the host refused");
    ok &= Expect(!run(matcher, off, 60000, 70000), "restored a display that never changed");
  }
  {
    Matcher matcher;
    run(matcher, on, 0, 5000);
    displays[0].current = {1920, 1080};
    // Người ngồi ở host tự chọn chế độ khác sau đó: tắt công tắc không được đè lên.
    displays[0].current = {1280, 800};
    ok &= Expect(!run(matcher, on, 5000, 60000), "fought the person at the host");
    ok &= Expect(!run(matcher, off, 60000, 70000), "overrode a mode that the person at the host chose");
  }
  {
    // Người ngồi ở host đổi sang 1280x800 rồi viewer đổi cỡ cửa sổ: tắt đi thì về 1280x800 của họ.
    displays[0].current = {3840, 2160};
    Matcher matcher;
    run(matcher, on, 0, 5000);
    displays[0].current = {1280, 800};
    auto wider = on;
    wider.area = {2560, 1440, 1};
    ok &= Expect(run(matcher, wider, 5000, 9000).has_value(), "ignored a new window size");
    displays[0].current = {2560, 1440};
    const auto undo = run(matcher, off, 9000, 12000);
    ok &= Expect(undo && undo->resolution == DisplayResolution{1280, 800},
                 "restored a mode that the person at the host had already left");
  }
  {
    displays[0].current = {3840, 2160};
    Matcher matcher;
    run(matcher, on, 0, 5000);
    displays[0].current = {1920, 1080};
    matcher.Keep(displays[0].display_key);
    ok &= Expect(!run(matcher, off, 5000, 9000), "undid the mode after the user picked a fixed resolution");
  }
  {
    displays[0].current = {3840, 2160};
    Matcher matcher;
    run(matcher, on, 0, 5000);
    displays[0].current = {1920, 1080};
    displays[0].display_key = "another-monitor";
    ok &= Expect(!run(matcher, off, 5000, 9000), "applied the mode of one monitor to another one");
    displays[0].display_key = "sample-display";
  }
  {
    // Host nhận yêu cầu đầu, từ chối yêu cầu sau: tắt đi vẫn phải về chế độ gốc, không kẹt ở yêu cầu đầu.
    displays[0].current = {3840, 2160};
    Matcher matcher;
    run(matcher, on, 0, 5000);
    displays[0].current = {1920, 1080};
    auto wider = on;
    wider.area = {2560, 1440, 1};
    ok &= Expect(run(matcher, wider, 5000, 9000).has_value(), "ignored a new window size");
    auto undo = run(matcher, off, 9000, 12000);
    ok &= Expect(undo && undo->resolution == DisplayResolution{3840, 2160},
                 "left the host in an older matched mode after it refused the last request");
    // Cả yêu cầu trả lại cũng bị từ chối: xin một lần thôi, nhưng lần bật rồi tắt sau vẫn nhớ chế độ gốc.
    ok &= Expect(!run(matcher, off, 12000, 60000), "asked again after the host refused to go back");
    run(matcher, on, 60000, 65000);
    undo = run(matcher, off, 65000, 68000);
    ok &= Expect(undo && undo->resolution == DisplayResolution{3840, 2160}, "forgot the original mode after a refusal");
  }
  {
    // Viewer khác chuyển màn hình của host: tab tự đi theo, nhưng không được đổi chế độ màn hình đó.
    displays = {Display(kDesktopModes, {1920, 1080}), Display(kDesktopModes, {3840, 2160})};
    displays[1].display_id = 1;
    displays[1].display_key = "second-display";
    Matcher matcher;
    const auto fits = run(matcher, on, 0, 5000);
    ok &= Expect(fits && fits->resolution == displays[0].current && fits->reason == DisplayResolutionReason::kFitWindow,
                 "did not tell the host that it uses a display that already fits");
    auto second = on;
    second.display = 1;
    matcher.Follow(1);
    ok &= Expect(!run(matcher, second, 5000, 60000), "resized the display that another viewer just switched to");
    auto wider = second;
    wider.area = {2560, 1440, 1};
    ok &= Expect(run(matcher, wider, 60000, 65000).has_value(), "ignored the window after its tab followed the host");
    run(matcher, on, 65000, 70000);
    ok &= Expect(run(matcher, second, 70000, 75000).has_value(), "ignored a tab that the user picked");
    // Vừa kết nối thì tab còn ở màn hình đầu một lúc rồi mới theo host: công tắc đang bật vẫn phải có tác dụng.
    Matcher connecting;
    run(connecting, on, 0, 400);
    connecting.Follow(1);
    ok &= Expect(run(connecting, second, 400, 5000).has_value(), "a new session never matched the display it shows");
    // Bấm đúng tab mà cửa sổ vừa tự đi theo: từ lúc đó người dùng muốn dùng màn hình này.
    Matcher clicking;
    run(clicking, on, 0, 5000);
    clicking.Follow(1);
    ok &= Expect(!run(clicking, second, 5000, 9000), "resized a display before its user picked the tab");
    clicking.Pick();
    ok &= Expect(run(clicking, second, 9000, 9100).has_value(), "ignored a click on the tab it had followed to");
    // Bấm lại tab đã xin rồi thì không xin nữa: người ngồi ở host có thể vừa chọn chế độ khác.
    clicking.Pick();
    ok &= Expect(!run(clicking, second, 9100, 60000), "asked again for a tab that was already matched");
  }
  {
    // Ngắt kết nối thì host đã trả chế độ gốc. Lần kết nối sau, chế độ trùng với chế độ cũ là của người khác.
    displays = {Display(kDesktopModes, {3840, 2160})};
    Matcher matcher;
    run(matcher, on, 0, 5000);
    const auto connected = std::move(displays);
    displays.clear();
    run(matcher, on, 5000, 5100);
    displays = connected;
    displays[0].current = {1920, 1080};
    run(matcher, on, 5100, 9000);
    ok &= Expect(!run(matcher, off, 9000, 12000), "restored a mode that belongs to the previous connection");
  }
  {
    // Phiên chuyển sang chỉ xem: không đổi gì nữa, nhưng đóng cửa sổ thì vẫn trả lại thứ nó đã đổi.
    displays[0].current = {3840, 2160};
    Matcher matcher;
    run(matcher, on, 0, 5000);
    displays[0].current = {1920, 1080};
    auto watching = on;
    watching.area = {2560, 1440, 1};
    watching.control = false;
    ok &= Expect(!run(matcher, watching, 5000, 60000), "a view-only session changed the host display");
    watching.enabled = false;
    const auto undo = run(matcher, watching, 60000, 62000);
    ok &= Expect(undo && undo->resolution == DisplayResolution{3840, 2160} &&
                     undo->reason == DisplayResolutionReason::kRelease,
                 "a view-only session kept the display that it had changed before");
  }
  {
    // Host mới tự biết chế độ cần về, nên luôn được báo: viewer khác có thể đang dùng đúng chế độ đó.
    displays[0].current = {1920, 1080};
    Matcher matcher;
    run(matcher, on, 0, 5000);
    auto tracked = off;
    tracked.tracked = true;
    ok &= Expect(run(matcher, tracked, 5000, 9000).has_value(), "did not tell the host that it stopped matching");
    run(matcher, on, 9000, 14000);
    displays[0].modes = {{1280, 720}};
    displays[0].current = {1280, 720};
    const auto change = run(matcher, tracked, 14000, 16000);
    ok &= Expect(change && SupportsDisplayResolution(displays[0], *change),
                 "kept a display whose old mode is no longer in the list");
  }
  return ok;
}

// Phía host: ai giữ chế độ nào, và màn hình về đâu khi người đó rời đi trong lúc người khác còn xem.
bool HostExamples() {
  bool ok = true;
  const DisplayResolution base{3840, 2160}, first{1920, 1080}, second{2560, 1440};
  std::vector<DisplayResolutionInfo> host{Display(kDesktopModes, base)};
  std::map<std::string, bool> present;
  MatchedDisplays matched;
  int64_t now = 0;
  bool refuses = false;
  const std::string key = host[0].display_key;
  const auto match = [&](const std::string& viewer, DisplayResolution mode, double refresh_rate = 0) {
    const auto before = host;
    host[0].current = mode;
    if (refresh_rate) host[0].refresh_rate = refresh_rate;
    present[viewer] = true;
    matched.Claim(viewer, [&present, viewer] { return present[viewer]; }, key, before, host);
  };
  int attempts = 0;
  const auto settle = [&] {
    for (const auto end = now + 20000; now < end; now += kTick)
      if (matched.Abandoned(now)) matched.Return(now, [&] { return host; }, [&](const auto& change, const auto&) {
        ++attempts;
        if (refuses) return false;
        host[0].current = change.resolution;
        host[0].refresh_rate = 50;
        return true;
      });
    return host[0].current;
  };
  const auto leaves = [&](const std::string& viewer) {
    present[viewer] = false;
    return settle();
  };
  match("a", first);
  match("b", second);
  ok &= Expect(settle() == second && attempts == 0, "moved a display while every viewer is still there");
  ok &= Expect(leaves("b") == first, "did not go back to the viewer that still matches");
  ok &= Expect(leaves("a") == base, "did not go back to the mode from before the first viewer");
  match("a", first);
  match("b", second);
  ok &= Expect(leaves("a") == second, "moved the display of the viewer that matched last");
  ok &= Expect(leaves("b") == base, "went to the mode of a viewer that had left before");
  // Hai viewer cùng cỡ: người đi trước không kéo màn hình khỏi người ở lại.
  match("a", first);
  match("b", first);
  ok &= Expect(leaves("a") == first && leaves("b") == base, "two viewers of the same size share one claim");
  // Cùng một viewer đổi cỡ cửa sổ vài lần rồi đi: về chế độ gốc, không về cỡ cửa sổ trước đó.
  match("a", first);
  match("a", second);
  ok &= Expect(leaves("a") == base, "went back to an older window size of the same viewer");
  // Hai viewer cùng cỡ nhưng hệ điều hành đặt tần số quét khác nhau: cả hai rời đi thì vẫn phải trả.
  match("a", first, 144);
  match("b", second, 60);
  match("b", first, 60);
  ok &= Expect(leaves("b") == first && leaves("a") == base, "kept the size of two viewers that both left");
  // Tắt công tắc mà vẫn kết nối. Nhả một màn hình không giữ thì không có gì xảy ra.
  match("a", first);
  matched.Release("b", key);
  ok &= Expect(settle() == first, "a viewer gave back a display it did not hold");
  matched.Release("a", key);
  ok &= Expect(settle() == base, "ignored a viewer that switched off");
  // Người ngồi ở host tự đổi: để yên, và từ đó chế độ của họ là chế độ cần trả về.
  match("a", first);
  host[0].current = {1280, 800};
  ok &= Expect(leaves("a") == DisplayResolution{1280, 800}, "overrode the person at the host");
  match("a", first);
  ok &= Expect(leaves("a") == DisplayResolution{1280, 800}, "forgot the mode that the person at the host chose");
  match("a", first);
  host[0].current = {1600, 900};
  match("b", second);
  ok &= Expect(leaves("b") == DisplayResolution{1600, 900}, "went back past the mode that the person at the host chose");
  ok &= Expect(leaves("a") == DisplayResolution{1600, 900}, "the first viewer still holds a display that the host took back");
  // Họ chỉ đổi mỗi tần số quét thì cũng là đã tự chọn.
  match("a", first);
  match("b", second);
  host[0].refresh_rate = 120;
  ok &= Expect(leaves("b") == second && leaves("a") == second, "overrode the refresh rate that the person at the host chose");
  match("a", first);
  host[0].refresh_rate = 144;
  match("b", base);
  ok &= Expect(leaves("a") == base && leaves("b") == first, "went back past the refresh rate that the person at the host chose");
  // Viewer khác chọn cố định đúng chế độ đang có: nó không còn thuộc về người đã xin trước.
  match("a", first);
  matched.Fix(key);
  ok &= Expect(leaves("a") == first, "undid the resolution that another viewer picked");
  // Hệ điều hành từ chối: thử vài lần rồi thôi, không thử mãi.
  host[0].current = base;
  match("a", first);
  refuses = true;
  attempts = 0;
  leaves("a");
  ok &= Expect(attempts == MatchedDisplays::kMaxAttempts, "tried " + std::to_string(attempts) + " times");
  refuses = false;
  ok &= Expect(settle() == first && attempts == MatchedDisplays::kMaxAttempts, "never gave up");
  // Rút màn hình ra thì quên luôn, cắm lại không bị đổi.
  match("a", second);
  const auto unplugged = std::move(host);
  host = {Display(kDesktopModes, base)};
  host[0].display_key = "another-monitor";
  ok &= Expect(leaves("a") == base, "moved another monitor");
  host = unplugged;
  ok &= Expect(settle() == second, "moved a monitor that had been unplugged");
  return ok;
}

// Màn hình tổng hợp của smoke phát hành: cửa sổ mà smoke khai báo phải chọn đúng chế độ thứ hai, ở mọi hệ
// số phóng của máy build, và một yêu cầu sai khoá hay sai chế độ phải bị từ chối như trên màn hình thật.
bool SmokeDisplaysBehaveLikeRealOnes() {
  namespace rs = crossdesk::release_smoke;
  bool ok = true;
  const auto matched = rs::MatchedMode(1280, 720);
  for (const double scale : {1.0, 1.25, 1.5, 1.75, 2.0, 3.0}) {
    const rs::SyntheticDisplays displays(1280, 720, false);
    ok &= Chooses(displays.Query()[0], {matched.width, matched.height, scale}, {matched.width, matched.height},
                  "smoke window at scale " + std::to_string(scale));
    ok &= Chooses(displays.Query()[0], {1280, 720, scale}, {1280, 720}, "full smoke window");
  }
  rs::SyntheticDisplays displays(1280, 720, true);
  ok &= Expect(displays.Matched() && !displays.AtOriginal(), "the smoke display does not start where a killed run left it");
  DisplayResolutionChange change{0, rs::SyntheticDisplays::Key(0), {1280, 720}};
  const auto undo = displays.Capture(change);
  ok &= Expect(displays.Apply(change) && displays.AtOriginal() && !displays.Matched(), "cannot restore the smoke display");
  ok &= Expect(undo && undo() && displays.Matched(), "the smoke display does not go back");
  ok &= Expect(displays.Current(0).width == matched.width && displays.Current(1).width == rs::SecondDisplay(1280, 720).width,
               "the smoke frames do not follow the mode");
  change.resolution = {1366, 768};
  ok &= Expect(!displays.Apply(change), "the smoke display took a mode it does not offer");
  change = {1, rs::SyntheticDisplays::Key(0), {1280, 720}};
  ok &= Expect(!displays.Apply(change) && !displays.Capture(change), "the smoke display took a request for another one");
  change.display_id = 2;
  ok &= Expect(!displays.Apply(change) && !displays.Capture(change), "the smoke host has only two displays");
  return ok;
}

}  // namespace

int main() {
  bool ok = ChooserExamples();
  ok &= MatcherExamples();
  ok &= HostExamples();
  ok &= SmokeDisplaysBehaveLikeRealOnes();
  const uint64_t scale = LongMode() ? 50 : 1;
  int failures = 0;
  for (uint64_t seed = 1; seed <= 4000 * scale && failures < 5; ++seed) failures += !ChooserProperties(seed);
  for (uint64_t seed = 1; seed <= 400 * scale && failures < 5; ++seed) {
    failures += !World(seed, 1).RunAlone();
    failures += !World(seed, 2 + int(seed % 2)).RunCrowd();
    failures += !World(seed, 2 + int(seed % 3)).RunDepartures();
  }
  if (!ok || failures) return 1;
  std::cout << "match_screen_test passed\n";
  return 0;
}
