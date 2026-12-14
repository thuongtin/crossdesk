#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <string>
#include <vector>

#include <display_stream_id.h>

#include "display_keeper_checks.h"
#include "gui/runtime/display_switch.h"
#include "gui/runtime/session_resume.h"

// Mô phỏng việc chuyển màn hình trong phiên: một host chỉ có một luồng chụp chung, nhiều viewer cùng
// xem. Viewer chạy đúng DisplayKeeper, Tracker và Subscriptions của ứng dụng; host, mạng và người dùng
// là mô hình theo seed. Điều phải giữ: khi mọi thứ lắng xuống thì tab khớp với hình đang thấy và hình
// vẫn chạy, lựa chọn của người dùng không bị giật đi giật lại, và không ai giành màn hình của ai.

namespace {

using namespace crossdesk::display_switch;
using crossdesk::MakeDisplayStreamId;
using crossdesk::auto_resume::DisplayKeeper;
using crossdesk::auto_resume::kNoHostFrame;
using crossdesk::auto_resume::StreamDisplayIndex;
using display_keeper_checks::Displays;
using display_keeper_checks::SeededRng;

constexpr int kMaxDisplays = 4;
constexpr int64_t kStep = 10, kUiTick = 20;
// Hết hạn một yêu cầu, rồi lắng xuống với cửa sổ riêng, cộng độ trễ và khung của màn hình đứng yên.
constexpr int64_t kQuiet = 9000;

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::string(value) == "1";
}

enum class Health { ok, refuses, dead };  // dead: host không chụp được, kể cả bằng luồng riêng

struct Frame {
  int64_t at;
  std::string stream;
};

struct Request {
  int64_t at;
  int slot;                // âm: danh sách màn hình cần luồng riêng
  std::vector<int> slots;
};

struct Viewer {
  // Mạng
  int64_t latency = 0;
  std::array<std::deque<Frame>, kMaxDisplays> streams;
  std::deque<Request> requests;
  // Host biết về viewer này
  std::vector<int> host_slots;
  // Phiên
  bool connected = false, main_visible = true, routed = false;
  int64_t reconnect_at = 0;
  Displays displays;
  std::vector<int> windows, minimized, subscribed;  // minimized là một phần của windows
  int selected = 0, host_display = kNoHostFrame;
  std::array<int64_t, kMaxDisplays> frame_at{};
  int shown = -1;
  int64_t shown_at = -1;
  DisplayKeeper keeper;
  Tracker tracker;
  // Oracle
  int pick = -1;           // màn hình vừa chọn, khi từ đó chưa ai khác đụng tới host
  int64_t last_request = 0;

  bool HasWindow(int slot) const { return std::binary_search(windows.begin(), windows.end(), slot); }
};

struct Scenario {
  int displays;
  bool labeled;            // host cũ không đánh số luồng thì cũng không có cửa sổ màn hình riêng
  std::array<Health, kMaxDisplays> health{};
  std::array<bool, kMaxDisplays> still{};
};

class World {
 public:
  World(uint64_t seed) : seed_(seed), rng_{seed * 0x9E3779B97F4A7C15ull + 11} {
    scenario_.displays = rng_.Range(2, kMaxDisplays);
    scenario_.labeled = rng_.Range(0, 9) > 0;
    for (int slot = 0; slot < scenario_.displays; ++slot) {
      scenario_.still[slot] = rng_.Range(0, 1) == 0;
      const int roll = rng_.Range(0, 99);
      // Màn hình 0 là mặc định của host lúc có viewer đầu tiên, nên nó phải chụp được.
      scenario_.health[slot] = slot == 0 || roll < 80 ? Health::ok : roll < 90 ? Health::refuses : Health::dead;
    }
    viewers_.resize(rng_.Range(1, 3));
    for (auto& viewer : viewers_) {
      viewer.latency = rng_.Range(0, 2) == 0 ? rng_.Range(150, 500) : rng_.Range(5, 60);
      viewer.reconnect_at = rng_.Range(0, 1500);
    }
  }

  bool Run() {
    const int64_t busy = rng_.Range(2000, 20000);
    for (now_ = 0; now_ < busy + kQuiet; now_ += kStep) {
      if (now_ < busy)
        for (auto& viewer : viewers_) UserStep(viewer);
      HostStep();
      for (auto& viewer : viewers_) {
        if (now_ < busy + kQuiet && !viewer.connected && now_ >= viewer.reconnect_at) Connect(viewer);
        Receive(viewer);
        if (now_ % kUiTick == 0 && !UiTick(viewer)) return false;
      }
    }
    bool ok = true;
    for (size_t index = 0; index < viewers_.size(); ++index) ok &= Settled(int(index), busy);
    return ok;
  }

 private:
  bool Fail(const std::string& message) const {
    std::cerr << "FAIL: seed " << seed_ << " at " << now_ << " ms: " << message << '\n';
    return false;
  }

  void Connect(Viewer& viewer) {
    viewer.connected = true;
    for (int slot = 0; slot < scenario_.displays; ++slot) viewer.displays.push_back({"Screen " + std::to_string(slot)});
    // SyncDisplayWindows đóng mọi cửa sổ riêng khi mất kết nối.
    viewer.windows.clear();
    viewer.minimized.clear();
    viewer.subscribed.clear();
    viewer.routed = false;
  }

  void Disconnect(Viewer& viewer) {
    viewer.connected = false;
    viewer.reconnect_at = now_ + rng_.Range(200, 3000);
    viewer.displays.clear();
    viewer.host_slots.clear();
    viewer.requests.clear();
    for (auto& stream : viewer.streams) stream.clear();
    viewer.host_display = kNoHostFrame;
    viewer.pick = -1;
  }

  void Send(Viewer& viewer, int slot, std::vector<int> slots = {}) {
    const int64_t last = viewer.requests.empty() ? 0 : viewer.requests.back().at;
    viewer.requests.push_back({std::max(last, now_ + viewer.latency + rng_.Range(0, 30)), slot, std::move(slots)});
  }

  // SwitchStreamDisplay của ứng dụng.
  bool Switch(Viewer& viewer, int slot) {
    if (!viewer.connected || slot < 0 || slot >= int(viewer.displays.size()) || viewer.HasWindow(slot)) return false;
    Send(viewer, slot);
    viewer.last_request = now_;
    viewer.tracker.Requested(now_);
    viewer.selected = slot;
    return true;
  }

  void UserStep(Viewer& viewer) {
    if (!viewer.connected || viewer.displays.empty()) return;
    const int roll = rng_.Range(0, 9999);
    const int slot = rng_.Range(0, scenario_.displays - 1);
    if (burst_ > 0 || roll < 60) {
      // Bấm liền vài tab.
      if (burst_ == 0 && rng_.Range(0, 2) == 0) burst_ = rng_.Range(1, 3);
      else if (burst_ > 0 && rng_.Range(0, 9) < 8) return;
      else if (burst_ > 0) --burst_;
      if (slot != viewer.selected && Switch(viewer, slot)) viewer.pick = slot;
    } else if (roll < 75 && scenario_.labeled && slot != viewer.selected && !viewer.HasWindow(slot)) {
      viewer.windows.insert(std::lower_bound(viewer.windows.begin(), viewer.windows.end(), slot), slot);
      viewer.routed = true;
    } else if (roll < 90 && !viewer.windows.empty()) {
      viewer.windows.erase(viewer.windows.begin() + rng_.Range(0, int(viewer.windows.size()) - 1));
    } else if (roll < 100) {
      viewer.main_visible = !viewer.main_visible;
    } else if (roll < 106) {
      Disconnect(viewer);
    } else if (roll < 126 && !viewer.windows.empty()) {
      // Thu nhỏ hoặc mở lại một cửa sổ riêng.
      const int window = viewer.windows[rng_.Range(0, int(viewer.windows.size()) - 1)];
      if (std::erase(viewer.minimized, window) == 0) viewer.minimized.push_back(window);
    }
  }

  void HostStep() {
    for (auto& viewer : viewers_) {
      while (!viewer.requests.empty() && viewer.requests.front().at <= now_) {
        const auto request = std::move(viewer.requests.front());
        viewer.requests.pop_front();
        if (request.slot < 0) {
          viewer.host_slots = request.slots;
          continue;
        }
        const bool works = scenario_.health[request.slot] == Health::ok;
        for (auto& other : viewers_)
          if (&other != &viewer || !works) other.pick = -1;
        if (works && request.slot != main_) {
          main_ = request.slot;
          next_[main_] = now_ + rng_.Range(20, 250);
        }
      }
    }
    for (int slot = 0; slot < scenario_.displays; ++slot) {
      const bool is_main = slot == main_;
      const bool wanted = is_main || std::any_of(viewers_.begin(), viewers_.end(), [&](const Viewer& viewer) {
        return std::binary_search(viewer.host_slots.begin(), viewer.host_slots.end(), slot);
      });
      if (!wanted || scenario_.health[slot] == Health::dead) {
        running_[slot] = false;
        continue;
      }
      // Bộ chụp riêng cũng cần thời gian khởi động.
      if (!running_[slot]) next_[slot] = std::max(next_[slot], now_ + rng_.Range(20, 250));
      running_[slot] = true;
      if (now_ < next_[slot]) continue;
      next_[slot] = now_ + (scenario_.still[slot] ? 1000 : 30);
      for (auto& viewer : viewers_) {
        if (!viewer.connected) continue;
        if (!is_main && !std::binary_search(viewer.host_slots.begin(), viewer.host_slots.end(), slot)) continue;
        auto& stream = viewer.streams[slot];
        const int64_t last = stream.empty() ? 0 : stream.back().at;
        stream.push_back({std::max(last, now_ + viewer.latency + rng_.Range(0, 80)),
                          scenario_.labeled ? MakeDisplayStreamId(slot) : "video"});
      }
    }
  }

  // PeerEventHandler::OnReceiveVideoBuffer cùng DisplayWindowFrames::Deliver.
  void Receive(Viewer& viewer) {
    for (int slot = 0; slot < scenario_.displays; ++slot) {
      auto& stream = viewer.streams[slot];
      for (; !stream.empty() && stream.front().at <= now_; stream.pop_front()) {
        const int display = StreamDisplayIndex(stream.front().stream);
        const bool to_window = viewer.routed && viewer.HasWindow(display);
        if (to_window) continue;
        if (display >= 0) viewer.frame_at[display] = now_;
        viewer.host_display = display;
        if (viewer.routed && display != viewer.selected) continue;
        viewer.shown = slot;
        viewer.shown_at = now_;
      }
    }
  }

  // SyncDisplayWindows rồi SyncStreamDisplayTabs.
  bool UiTick(Viewer& viewer) {
    const int count = int(viewer.displays.size());
    std::erase_if(viewer.windows, [&](int slot) { return !viewer.connected || slot >= count || slot == viewer.selected; });
    if (viewer.connected) {
      std::erase_if(viewer.minimized, [&](int slot) { return !viewer.HasWindow(slot); });
      auto visible = viewer.windows;
      std::erase_if(visible, [&](int slot) { return std::ranges::count(viewer.minimized, slot) > 0; });
      auto wanted = Subscriptions(std::move(visible), !viewer.windows.empty(), viewer.selected, count,
                                  viewer.main_visible);
      if (wanted != viewer.subscribed) {
        Send(viewer, -1, wanted);
        viewer.subscribed = std::move(wanted);
        viewer.tracker.Hold();
      }
    }
    const auto restore = viewer.keeper.Observe(viewer.displays, viewer.selected, viewer.host_display);
    if (viewer.selected >= count) viewer.selected = 0;
    if (restore.request >= 0 && viewer.connected) {
      Switch(viewer, restore.request);
      viewer.keeper.Done();
    }
    if (restore.follow >= 0) viewer.selected = restore.follow;
    if (!viewer.windows.empty() && !viewer.main_visible) {
      viewer.tracker.Hold();
      return true;
    }
    const int host = viewer.host_display;
    const int shown = viewer.tracker.Observe(viewer.selected, count,
        {host, host >= 0 ? viewer.frame_at[host] : 0, viewer.frame_at[viewer.selected]}, viewer.routed, now_);
    if (shown < 0 || viewer.HasWindow(shown)) return true;
    if (!scenario_.labeled) return Fail("followed a host that does not label its streams");
    if (viewer.pick == viewer.selected)
      return Fail("left display " + std::to_string(viewer.selected) + ", which the user picked and the host accepted, for " +
                  std::to_string(shown));
    if (!viewer.windows.empty() && scenario_.health[viewer.selected] != Health::dead)
      return Fail("left display " + std::to_string(viewer.selected) + " although the host sends it on its own stream");
    viewer.selected = shown;
    return true;
  }

  bool Settled(int index, int64_t busy) const {
    const auto& viewer = viewers_[index];
    const std::string who = "viewer " + std::to_string(index);
    // Viewer không xin gì để đáp lại lựa chọn của viewer khác; chỉ lần nối lại cuối cùng được xin muộn.
    if (viewer.last_request > busy + 4500) return Fail(who + " still asks the host for a display");
    if (!viewer.windows.empty() && !viewer.main_visible) return true;
    // Màn hình host đang chiếu nằm trong cửa sổ riêng, còn màn hình của tab thì host không chụp được.
    if (viewer.HasWindow(main_) && scenario_.health[viewer.selected] == Health::dead) return true;
    const int64_t silent = now_ - viewer.shown_at;
    if (viewer.shown_at < 0 || silent > 1500)
      return Fail(who + " has a frozen picture for " + std::to_string(silent) + " ms (tab " +
                  std::to_string(viewer.selected) + ", host shows " + std::to_string(main_) + ")");
    if (scenario_.labeled && viewer.shown != viewer.selected)
      return Fail(who + " shows display " + std::to_string(viewer.shown) + " under tab " + std::to_string(viewer.selected));
    return true;
  }

  uint64_t seed_;
  SeededRng rng_;
  Scenario scenario_{};
  std::vector<Viewer> viewers_;
  int main_ = 0, burst_ = 0;
  std::array<int64_t, kMaxDisplays> next_{};
  std::array<bool, kMaxDisplays> running_{};
  int64_t now_ = 0;
};

bool SubscriptionExamples() {
  using Slots = std::vector<int>;
  bool ok = Expect(Subscriptions({}, false, 0, 3, true).empty(),
                   "asked for a separate stream without a detached window");
  ok &= Expect(Subscriptions({2}, true, 0, 3, true) == Slots({0, 2}) &&
                   Subscriptions({0}, true, 2, 3, true) == Slots({0, 2}),
               "the main tab is not subscribed next to a detached window");
  ok &= Expect(Subscriptions({}, true, 1, 3, true) == Slots({1}),
               "the main tab is not subscribed when every detached window is minimized");
  ok &= Expect(Subscriptions({}, true, 1, 3, false).empty(), "asked for a stream that nobody sees");
  ok &= Expect(Subscriptions({1, 2}, true, 1, 3, true) == Slots({1, 2}), "subscribed a display twice");
  ok &= Expect(Subscriptions({1}, true, 0, 3, false) == Slots({1}), "subscribed a hidden main view");
  ok &= Expect(Subscriptions({1}, true, 3, 3, true) == Slots({1}) && Subscriptions({1}, true, -1, 3, true) == Slots({1}),
               "subscribed a display the host does not have");
  return ok;
}

// Các mốc thời gian quan trọng, đặt tay để đọc được ý định.
bool TrackerExamples() {
  bool ok = true;
  // Chạy nhịp 20 ms, khung mới nhất luôn vừa đến; trả về lúc tracker đi theo, hoặc -1.
  const auto follows = [](Tracker& tracker, int selected, int host, bool windows, int64_t from, int64_t until,
                          int64_t selected_at = 0, int count = 3) {
    for (int64_t now = from; now < until; now += kUiTick)
      if (const int shown = tracker.Observe(selected, count, {host, now, selected_at}, windows, now); shown >= 0)
        return shown == host ? now : int64_t{-2};
    return int64_t{-1};
  };
  Tracker other;
  ok &= Expect(follows(other, 0, 0, false, 1000, 9000) == -1, "left the display the host shows");
  ok &= Expect(follows(other, 0, 2, false, 9000, 20000) == 9300, "did not follow another viewer's choice at once");
  Tracker refused;
  refused.Requested(1000);
  ok &= Expect(follows(refused, 1, 0, false, 1000, 20000) == 4000, "did not notice that the host refused the switch");
  Tracker windows;
  ok &= Expect(follows(windows, 0, 2, true, 5000, 20000) == 7000, "judged a session with detached windows too early");
  Tracker arriving;
  ok &= Expect(follows(arriving, 0, 2, true, 5000, 7900, 6000) == -1,
               "left a display whose own stream had sent a frame within the idle refresh interval");
  Tracker unlabeled;
  ok &= Expect(follows(unlabeled, 1, crossdesk::auto_resume::kUnlabeledHostStream, false, 0, 9000) == -1 &&
                   follows(unlabeled, 1, 5, false, 9000, 20000) == -1,
               "followed a stream that names no display of the host");
  // Màn hình cắm thêm sau khi kết nối được gửi dưới tên luồng cũ.
  Tracker added;
  ok &= Expect(follows(added, 0, 0, false, 0, 1000, 0, 2) == -1 && follows(added, 2, 0, false, 1000, 20000, 0, 3) == -1,
               "left a display that was plugged in after connecting");
  added.Observe(0, 0, {}, false, 20000);
  ok &= Expect(follows(added, 2, 0, false, 21000, 30000, 0, 3) == 21300, "kept the display count of the old connection");
  Tracker hidden;
  ok &= Expect(follows(hidden, 0, 2, true, 1000, 2500) == -1, "judged a session with detached windows too early");
  hidden.Hold();
  ok &= Expect(follows(hidden, 0, 2, true, 60000, 90000) == 62000, "a hidden main view counted as a frozen one");
  return ok;
}

}  // namespace

int main() {
  bool ok = SubscriptionExamples();
  ok &= TrackerExamples();
  const uint64_t seeds = LongMode() ? 60000 : 1500;
  int failures = 0;
  for (uint64_t seed = 1; seed <= seeds && failures < 5; ++seed)
    if (!World(seed).Run()) ++failures;
  if (!ok || failures) return 1;
  std::cout << "display_switch_test passed\n";
  return 0;
}
