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

#include <display_stream_id.h>

#include "display_keeper_checks.h"
#include "gui/runtime/display_switch.h"
#include "gui/runtime/session_resume.h"
#include "platform/video_renderer.h"
#include "runtime/display_window_frame.h"
#include "runtime/display_window_frames.h"

// Mô phỏng việc chuyển màn hình trong phiên. Viewer chạy đúng DisplayWindowFrames (biên dịch từ
// display_window_frames.cpp), DisplayKeeper và Subscriptions của ứng dụng, theo thứ tự của
// SyncDisplayWindows rồi SyncStreamDisplayTabs; host, mạng và người dùng là mô hình theo seed. Host
// có hai đời: host cũ chỉ có một luồng chụp chung cho mọi viewer (có bản còn không đánh số luồng), host
// mới giữ màn hình riêng cho từng controller (upstream 90eee20c). Điều phải giữ: khi mọi thứ lắng xuống
// thì tab khớp với hình đang thấy và hình vẫn chạy, lựa chọn host đã nhận không bị giật đi, và không
// viewer nào xin host gì để đáp lại lựa chọn của viewer khác.
// Mô hình mạng: một đường truyền cho mỗi viewer nên khung ráp xong theo thứ tự gửi; bộ giải mã của
// từng luồng trả khung lệch nhau. Khung cũ được truyền lại sau khi mất gói không nằm trong mô hình:
// DisplayWindowFrames::Deliver sẽ cho tab nhảy về màn hình cũ trong một khung.

namespace crossdesk {
// Khung gửi cho cửa sổ riêng trong mô phỏng có kích thước 0, nên DisplayWindowFrame::Update trả về
// trước khi dùng renderer.
std::unique_ptr<VideoRenderer> CreateVideoRenderer() { return nullptr; }
}  // namespace crossdesk

namespace {

using crossdesk::MakeDisplayStreamId;
using crossdesk::auto_resume::DisplayKeeper;
using crossdesk::auto_resume::kNoHostFrame;
using crossdesk::auto_resume::StreamDisplayIndex;
using crossdesk::display_switch::Subscriptions;
using crossdesk::gui_detail::DisplayWindowFrame;
using crossdesk::gui_detail::DisplayWindowFrames;
using display_keeper_checks::Displays;
using display_keeper_checks::SeededRng;
using Clock = DisplayWindowFrames::Clock;

constexpr int kMaxDisplays = 4;
constexpr int kMaxResolutionDisplays = 16;  // như gui_application.cpp
constexpr int64_t kStep = 10, kUiTick = 20;
// Hết hạn một yêu cầu, rồi lắng xuống với cửa sổ riêng, cộng độ trễ và khung của màn hình đứng yên.
constexpr int64_t kQuiet = 9000;

Clock::time_point At(int64_t ms) { return Clock::time_point{} + std::chrono::hours(1) + std::chrono::milliseconds(ms); }

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::string(value) == "1";
}

MiniRtcVideoFrame VideoFrame(int64_t received_ms) {
  MiniRtcVideoFrame frame{};
  frame.received_timestamp = uint64_t(received_ms + 1) * 1000;
  return frame;
}

enum class Health { ok, refuses, dead };  // dead: host không chụp được, kể cả bằng luồng riêng

struct Frame {
  int64_t sent;      // lúc host gửi
  int64_t at;        // lúc giải mã xong, giao cho ứng dụng
  int64_t received;  // lúc ráp xong
  std::string stream;
};

struct Request {
  int64_t at;
  int slot;                // âm: danh sách màn hình cần luồng riêng
  std::vector<int> slots;
};

struct Viewer {
  // Mạng
  int64_t latency = 0, last_received = 0;
  std::array<std::deque<Frame>, kMaxDisplays> streams;
  std::deque<Request> requests;
  // Host biết về viewer này
  std::vector<int> host_slots;
  int host_main = 0;  // host mới: màn hình chính của riêng viewer này
  // Phiên (RemoteSession và StreamView)
  bool connected = false, main_visible = true, subscription_reset = false;
  int64_t reconnect_at = 0;
  Displays displays;
  std::unique_ptr<DisplayWindowFrames> frames = std::make_unique<DisplayWindowFrames>();
  std::map<int, std::shared_ptr<DisplayWindowFrame>> windows;
  std::vector<int> minimized, subscribed;  // minimized là một phần của windows
  std::optional<std::pair<int, int>> detach_after_switch;
  int selected = 0, host_display = kNoHostFrame;
  std::vector<int> requested;
  int shown = -1;
  int64_t shown_at = -1;
  DisplayKeeper keeper;
  // Oracle
  int pick = -1;  // màn hình host đã nhận cho viewer này, khi từ đó chưa ai khác đụng tới host
  int64_t pick_at = 0;
  // Đã thấy khung của pick mà host gửi sau lúc nhận yêu cầu. Trước đó, khung host gửi từ trước (của
  // các tab bấm liền trước) còn trên đường, và tab đi theo đúng hình đang thấy.
  bool pick_seen = false;
  int64_t last_request = 0;

  bool HasWindow(int slot) const { return windows.contains(slot); }
  std::vector<int> Tabs() const {
    std::vector<int> tabs;
    for (int slot = 0; slot < int(displays.size()); ++slot)
      if (!HasWindow(slot)) tabs.push_back(slot);
    return tabs;
  }
};

struct Scenario {
  int displays;
  bool per_controller;  // host mới: mỗi controller một màn hình chính
  bool labeled;         // host cũ không đánh số luồng thì cũng không có cửa sổ màn hình riêng
  std::array<Health, kMaxDisplays> health{};
  std::array<bool, kMaxDisplays> still{};
};

class World {
 public:
  explicit World(uint64_t seed) : seed_(seed), rng_{seed * 0x9E3779B97F4A7C15ull + 11} {
    scenario_.displays = rng_.Range(2, kMaxDisplays);
    scenario_.per_controller = rng_.Range(0, 1) == 0;
    scenario_.labeled = scenario_.per_controller || rng_.Range(0, 9) > 0;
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
        if (!viewer.connected && now_ >= viewer.reconnect_at) Connect(viewer);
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

  // Danh sách màn hình đến cùng thông tin host (peer_data_callbacks.cpp).
  void Connect(Viewer& viewer) {
    viewer.connected = true;
    for (int slot = 0; slot < scenario_.displays; ++slot) viewer.displays.push_back({"Screen " + std::to_string(slot)});
    viewer.frames->SetDisplayCount(viewer.displays.size());
    viewer.host_main = 0;
  }

  // peer_event_handler.cpp khi mất kết nối.
  void Disconnect(Viewer& viewer) {
    viewer.connected = false;
    viewer.reconnect_at = now_ + rng_.Range(200, 3000);
    viewer.displays.clear();
    viewer.frames->SetDisplayCount(0);
    viewer.subscription_reset = true;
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

  // GuiApplication::SwitchStreamDisplay.
  bool Switch(Viewer& viewer, int slot) {
    if (!viewer.connected || slot < 0 || slot >= int(viewer.displays.size()) || viewer.HasWindow(slot)) return false;
    Send(viewer, slot);
    viewer.last_request = now_;
    viewer.detach_after_switch.reset();
    if (std::ranges::find(viewer.requested, slot) == viewer.requested.end()) viewer.requested.push_back(slot);
    viewer.frames->Request(slot, At(now_));
    return true;
  }

  // on_open_display_window.
  void OpenWindow(Viewer& viewer, int tab) {
    const auto tabs = viewer.Tabs();
    if (tab >= int(tabs.size()) || tabs.size() < 2 || !scenario_.labeled || !viewer.connected) return;
    const int slot = tabs[tab];
    if (slot == viewer.selected) {
      const int next = tabs[tab == 0 ? 1 : tab - 1];
      if (Switch(viewer, next)) viewer.detach_after_switch.emplace(slot, next);
      return;
    }
    auto frame = viewer.frames->Open(slot, nullptr);
    if (!frame) return;
    viewer.windows.emplace(slot, std::move(frame));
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
      if (slot != viewer.selected) Switch(viewer, slot);
    } else if (roll < 75) {
      OpenWindow(viewer, rng_.Range(0, scenario_.displays - 1));
    } else if (roll < 90 && !viewer.windows.empty()) {
      // Đóng cửa sổ: SyncDisplayWindows thấy cửa sổ không còn hiện và gỡ nó ở nhịp sau.
      auto it = viewer.windows.begin();
      std::advance(it, rng_.Range(0, int(viewer.windows.size()) - 1));
      closed_.push_back({&viewer, it->first});
    } else if (roll < 100) {
      viewer.main_visible = !viewer.main_visible;
    } else if (roll < 106) {
      Disconnect(viewer);
    } else if (roll < 126 && !viewer.windows.empty()) {
      // Thu nhỏ hoặc mở lại một cửa sổ riêng.
      auto it = viewer.windows.begin();
      std::advance(it, rng_.Range(0, int(viewer.windows.size()) - 1));
      if (std::erase(viewer.minimized, it->first) == 0) viewer.minimized.push_back(it->first);
    }
  }

  int MainOf(const Viewer& viewer) const { return scenario_.per_controller ? viewer.host_main : main_; }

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
        if (!works) {
          viewer.pick = -1;
          continue;
        }
        viewer.pick = request.slot;
        viewer.pick_at = now_;
        viewer.pick_seen = false;
        if (scenario_.per_controller) {
          // Màn hình đã có viewer khác dùng thì host chụp riêng, không chuyển luồng của họ.
          if (request.slot != viewer.host_main) next_[request.slot] = std::max(next_[request.slot], now_ + rng_.Range(20, 250));
          viewer.host_main = request.slot;
          continue;
        }
        for (auto& other : viewers_)
          if (&other != &viewer) other.pick = -1;
        if (request.slot != main_) {
          main_ = request.slot;
          next_[main_] = now_ + rng_.Range(20, 250);
        }
      }
    }
    for (int slot = 0; slot < scenario_.displays; ++slot) {
      const auto wants = [&](const Viewer& viewer) {
        return viewer.connected && (MainOf(viewer) == slot ||
                                    std::binary_search(viewer.host_slots.begin(), viewer.host_slots.end(), slot));
      };
      const bool wanted = (!scenario_.per_controller && slot == main_) ||
                          std::any_of(viewers_.begin(), viewers_.end(), wants);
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
        if (!wants(viewer)) continue;
        // Một đường truyền: khung ráp xong theo thứ tự gửi. Bộ giải mã của mỗi luồng chạy riêng.
        // minirtc ghi mốc nhận theo µs nên hai khung không bao giờ trùng mốc; ở đây tăng tối thiểu 1 ms.
        viewer.last_received = std::max(viewer.last_received + 1, now_ + viewer.latency + rng_.Range(0, 80));
        auto& stream = viewer.streams[slot];
        const int64_t last = stream.empty() ? 0 : stream.back().at;
        stream.push_back({now_, std::max(last, viewer.last_received + rng_.Range(0, 40)), viewer.last_received,
                          scenario_.labeled ? MakeDisplayStreamId(slot) : "video"});
      }
    }
  }

  // PeerEventHandler::OnReceiveVideoBuffer.
  void Receive(Viewer& viewer) {
    for (;;) {
      int next = -1;
      for (int slot = 0; slot < scenario_.displays; ++slot) {
        const auto& stream = viewer.streams[slot];
        if (!stream.empty() && stream.front().at <= now_ &&
            (next < 0 || stream.front().at < viewer.streams[next].front().at))
          next = slot;
      }
      if (next < 0) return;
      const auto frame = std::move(viewer.streams[next].front());
      viewer.streams[next].pop_front();
      const int slot = viewer.frames->Deliver(frame.stream, VideoFrame(frame.received));
      if (slot < 0) continue;
      if (slot == viewer.pick && frame.sent >= viewer.pick_at) viewer.pick_seen = true;
      viewer.host_display = StreamDisplayIndex(frame.stream);
      viewer.shown = next;
      viewer.shown_at = now_;
    }
  }

  // SyncDisplayWindows rồi SyncStreamDisplayTabs.
  bool UiTick(Viewer& viewer) {
    const bool available = scenario_.labeled && viewer.connected;
    if (std::exchange(viewer.subscription_reset, false)) {
      viewer.subscribed.clear();
      viewer.detach_after_switch.reset();
      if (viewer.windows.empty()) viewer.frames->Reset();
    }
    const auto selection = viewer.frames->Poll(At(now_));
    if (viewer.selected != selection.current) {
      if (viewer.connected && selection.current >= 0 &&
          std::ranges::find(viewer.requested, selection.current) == viewer.requested.end()) {
        // Tab tự đi theo host.
        if (!scenario_.labeled) return Fail("followed a host that does not label its streams");
        if (viewer.pick_seen && viewer.pick == viewer.selected)
          return Fail("left display " + std::to_string(viewer.selected) +
                      ", which the user picked and the host accepted, for " + std::to_string(selection.current));
      }
      viewer.selected = selection.current;
    }
    if (selection.pending < 0) viewer.requested.clear();
    if (viewer.detach_after_switch && selection.pending < 0) {
      const auto [slot, replacement] = *viewer.detach_after_switch;
      viewer.detach_after_switch.reset();
      const auto tabs = viewer.Tabs();
      const auto tab = std::find(tabs.begin(), tabs.end(), slot);
      if (available && replacement == selection.current && tab != tabs.end()) OpenWindow(viewer, int(tab - tabs.begin()));
    }
    for (const auto& [owner, slot] : closed_)
      if (auto it = viewer.windows.find(slot); owner == &viewer && it != viewer.windows.end())
        it->second = nullptr;  // đánh dấu: cửa sổ đã đóng
    std::erase_if(closed_, [&](const auto& item) { return item.first == &viewer; });
    if (!(viewer.windows.empty() && viewer.subscribed.empty())) {
      const int count = int(viewer.displays.size());
      const int selected = viewer.selected < count ? viewer.selected : 0;
      std::vector<int> requested;
      for (auto it = viewer.windows.begin(); it != viewer.windows.end();) {
        const int slot = it->first;
        if (!available || slot >= count || slot == selected || !it->second) {
          viewer.frames->Close(slot);
          std::erase(viewer.minimized, slot);
          it = viewer.windows.erase(it);
          continue;
        }
        if (std::ranges::count(viewer.minimized, slot) == 0) requested.push_back(slot);
        ++it;
      }
      requested = Subscriptions(std::move(requested), !viewer.windows.empty(), selected,
                                std::min(count, kMaxResolutionDisplays), viewer.main_visible);
      if (!available) {
        viewer.subscribed.clear();
        viewer.frames->Reset();
      } else if (requested != viewer.subscribed) {
        Send(viewer, -1, requested);
        viewer.subscribed = std::move(requested);
      }
      if (viewer.windows.empty() && viewer.subscribed.empty()) {
        // RTT đo được của phiên lệch quanh giá trị thật.
        const auto rtt = std::chrono::milliseconds(2 * viewer.latency * rng_.Range(80, 120) / 100);
        viewer.frames->Unsubscribed(rtt, At(now_));
      }
    }
    const auto restore = viewer.keeper.Observe(viewer.displays, viewer.selected, viewer.host_display);
    if (restore.request >= 0 && viewer.connected) {
      Switch(viewer, restore.request);
      viewer.keeper.Done();
    }
    return true;
  }

  bool Settled(int index, int64_t busy) const {
    const auto& viewer = viewers_[index];
    const std::string who = "viewer " + std::to_string(index);
    // Viewer không xin gì để đáp lại lựa chọn của viewer khác; chỉ lần nối lại cuối cùng được xin muộn.
    if (viewer.last_request > busy + 4500) return Fail(who + " still asks the host for a display");
    if (!viewer.windows.empty() && !viewer.main_visible) return true;
    // Màn hình host đang chiếu nằm trong cửa sổ riêng, còn màn hình của tab thì host không chụp được.
    if (viewer.HasWindow(MainOf(viewer)) && scenario_.health[viewer.selected] == Health::dead) return true;
    const int64_t silent = now_ - viewer.shown_at;
    if (viewer.shown_at < 0 || silent > 1500)
      return Fail(who + " has a frozen picture for " + std::to_string(silent) + " ms (tab " +
                  std::to_string(viewer.selected) + ", host shows " + std::to_string(MainOf(viewer)) + ")");
    if (scenario_.labeled && viewer.shown != viewer.selected)
      return Fail(who + " shows display " + std::to_string(viewer.shown) + " under tab " + std::to_string(viewer.selected));
    return true;
  }

  uint64_t seed_;
  SeededRng rng_;
  Scenario scenario_{};
  std::vector<Viewer> viewers_;
  std::vector<std::pair<Viewer*, int>> closed_;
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

// Các mốc quan trọng của DisplayWindowFrames, đặt tay để đọc được ý định.
bool SelectionExamples() {
  bool ok = true;
  int64_t received = 0;
  const auto deliver = [&](DisplayWindowFrames& frames, const std::string& stream) {
    return frames.Deliver(stream, VideoFrame(received += 10));
  };
  DisplayWindowFrames other;
  other.SetDisplayCount(3);
  ok &= Expect(deliver(other, "Display1") == 0 && other.Poll(At(0)).current == 0, "left the display the host shows");
  ok &= Expect(deliver(other, "Display3") == 2 && other.Poll(At(20)).current == 2,
               "did not follow another viewer's choice");
  DisplayWindowFrames refused;
  refused.SetDisplayCount(3);
  refused.Request(1, At(1000));
  deliver(refused, "Display1");
  ok &= Expect(refused.Poll(At(2900)).current == 0 && refused.Poll(At(2900)).pending == 1,
               "gave up on a switch the host may still make");
  ok &= Expect(refused.Poll(At(3000)).pending == -1 && refused.Poll(At(3000)).current == 0,
               "did not notice that the host refused the switch");
  DisplayWindowFrames late;
  late.SetDisplayCount(3);
  late.Request(1);
  ok &= Expect(late.Deliver("Display2", VideoFrame(500)) == 1 && late.Deliver("Display1", VideoFrame(400)) < 0 &&
                   late.Poll(Clock::now()).current == 1,
               "a frame decoded late moved the tab back to the old display");
  DisplayWindowFrames unlabeled;
  unlabeled.SetDisplayCount(3);
  ok &= Expect(deliver(unlabeled, "video") == 0 && unlabeled.Poll(At(0)).current == 0,
               "followed a stream that names no display of the host");
  unlabeled.Request(2, At(0));
  ok &= Expect(deliver(unlabeled, "video") == 2 && unlabeled.Poll(At(20)).current == 2 &&
                   unlabeled.Poll(At(20)).pending == -1,
               "a host that does not label its streams never confirms a switch");
  DisplayWindowFrames windows;
  windows.SetDisplayCount(3);
  const auto window = windows.Open(2, nullptr);
  ok &= Expect(window != nullptr && !windows.Open(0, nullptr), "opened a window for the display of the main tab");
  ok &= Expect(deliver(windows, "Display3") < 0 && windows.Poll(At(0)).current == 0,
               "the main tab followed a display shown in its own window");
  ok &= Expect(deliver(windows, "Display2") < 0 && windows.Poll(At(0)).current == 0,
               "the main tab followed another viewer next to a detached window");
  windows.Close(2);
  windows.Unsubscribed({}, At(1000));
  ok &= Expect(deliver(windows, "Display2") < 0 && windows.Poll(At(1400)).current == 0,
               "followed the host before queued frames of the detached window drained");
  windows.Poll(At(1500));
  ok &= Expect(deliver(windows, "Display2") == 1 && windows.Poll(At(1500)).current == 1,
               "never followed the host again after the last window closed");
  // RTT 800 ms: khung của luồng riêng còn tới tới khoảng 1 s sau khi viewer gửi lệnh hủy.
  DisplayWindowFrames slow;
  slow.SetDisplayCount(3);
  ok &= Expect(slow.Open(2, nullptr) != nullptr, "refused a window for a display next to the main tab");
  slow.Close(2);
  slow.Unsubscribed(std::chrono::milliseconds(800), At(1000));
  slow.Poll(At(2000));
  ok &= Expect(deliver(slow, "Display3") < 0 && slow.Poll(At(2400)).current == 0,
               "a slow link showed a queued frame of the closed window in the main view");
  slow.Poll(At(2450));
  ok &= Expect(deliver(slow, "Display2") == 1 && slow.Poll(At(2450)).current == 1,
               "a slow link never followed the host again after the last window closed");
  DisplayWindowFrames shrink;
  shrink.SetDisplayCount(3);
  deliver(shrink, "Display3");
  shrink.SetDisplayCount(2);
  ok &= Expect(shrink.Poll(At(0)).current == 0 && deliver(shrink, "Display3") < 0,
               "kept a display the host no longer has");
  return ok;
}

}  // namespace

int main() {
  bool ok = SubscriptionExamples();
  ok &= SelectionExamples();
  const uint64_t seeds = LongMode() ? 60000 : 1500;
  int failures = 0;
  for (uint64_t seed = 1; seed <= seeds && failures < 5; ++seed)
    if (!World(seed).Run()) ++failures;
  if (!ok || failures) return 1;
  std::cout << "display_switch_test passed\n";
  return 0;
}
