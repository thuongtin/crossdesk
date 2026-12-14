#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "still_frame_refresh.h"

namespace {

using crossdesk::StillFrameRefresh;
using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using std::chrono::milliseconds;
using Policy = std::function<TimePoint(TimePoint last_change, TimePoint last_delivery)>;

// Độ trễ lớn nhất giữa mốc đến hạn và lúc luồng capture thức dậy trong mô phỏng.
constexpr milliseconds kMaxWakeJitter{5};
// Yêu cầu tuyệt đối, không suy ra từ hằng số đang kiểm: bench wan-scroll-app (docs/VERIFY.md)
// cho thấy bộ mã hoá cần chừng này bản lặp trong 2 s sau khi dừng cuộn để chữ nét lại.
constexpr milliseconds kSharpenWindow{2000};
constexpr long kMinSharpenRepeats = 18;
constexpr long kMaxSharpenRepeats = 20;

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

std::string ReadSource(const char* relative) {
  // Đi ngược từ thư mục chạy test lên gốc repo để đọc mã nguồn thật.
  for (auto dir = std::filesystem::current_path(); !dir.empty(); dir = dir.parent_path()) {
    const auto file = dir / relative;
    if (std::filesystem::exists(dir / "xmake.lua") && std::filesystem::exists(file)) {
      std::ifstream stream(file, std::ios::binary);
      std::ostringstream content;
      content << stream.rdbuf();
      return content.str();
    }
    if (dir == dir.parent_path()) break;
  }
  return {};
}

// splitmix64: seed cố định để mỗi lần chạy lặp lại đúng cùng một dòng thời gian.
uint64_t Next(uint64_t& state) {
  uint64_t z = (state += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

int64_t Between(uint64_t& state, int64_t low, int64_t high) {
  return low + static_cast<int64_t>(Next(state) % static_cast<uint64_t>(high - low + 1));
}

bool PolicyValues() {
  using S = StillFrameRefresh;
  bool ok = true;
  ok &= Expect(S::Interval(Clock::duration::zero()) == S::kSettleInterval, "no settle right after a change");
  ok &= Expect(S::Interval(S::kSettleWindow - std::chrono::nanoseconds(1)) == S::kSettleInterval,
               "settle window ends early");
  ok &= Expect(S::Interval(S::kSettleWindow) == S::kIdleInterval, "settle window does not end");
  ok &= Expect(S::Interval(std::chrono::hours(5)) == S::kIdleInterval, "long idle is not 1 s");
  ok &= Expect(S::Interval(-std::chrono::nanoseconds(1)) == S::kIdleInterval,
               "negative age must use the idle cadence");
  // 100 ms dài hơn chu kỳ của viewer 15 fps (66,7 ms) nên bộ giới hạn khung không bỏ bản lặp.
  ok &= Expect(S::kSettleInterval * 15 > std::chrono::seconds(1), "settle repeats exceed a 15 fps viewer");
  ok &= Expect(S::kSettleWindow / S::kSettleInterval <= 20, "settle burst sends more than 20 repeats");
  const TimePoint base{std::chrono::seconds(100)};
  ok &= Expect(S::NextRepeat(base, base) == base + S::kSettleInterval, "first repeat not 100 ms after change");
  ok &= Expect(S::NextRepeat(base, base + std::chrono::seconds(3)) == base + std::chrono::seconds(4),
               "idle repeat not 1 s after last delivery");
  ok &= Expect(S::NextRepeat(base + milliseconds(500), base) == base + milliseconds(500),
               "a newer change or refresh request is not due at once");
  ok &= Expect(S::NextRepeat(TimePoint{}, base) == base + S::kIdleInterval,
               "a capturer without a change must use the idle cadence");
  return ok;
}

struct Delivery {
  TimePoint at;
  enum Kind { kChange, kRepeat, kRefreshRepeat } kind;
  TimePoint last_change;  // Mốc đổi có hiệu lực ngay trước lần gửi này.
};

struct Timeline {
  std::vector<TimePoint> changes;
  std::vector<TimePoint> refreshes;  // RefreshStillFrame: viewer vừa bỏ tạm dừng.
  TimePoint end;
};

// Dòng thời gian ngẫu nhiên: các đợt cuộn (khung đổi mỗi 5 đến 80 ms), xen giữa là
// khoảng đứng yên ngắn, vừa hoặc dài; thỉnh thoảng có yêu cầu làm nét giữa lúc đứng yên.
Timeline MakeTimeline(uint64_t seed) {
  uint64_t state = seed;
  Timeline timeline;
  TimePoint t{std::chrono::seconds(1000)};
  for (int burst = 0; burst < 12; ++burst) {
    const int64_t frames = Between(state, 1, 40);
    for (int64_t i = 0; i < frames; ++i) {
      timeline.changes.push_back(t);
      t += milliseconds(Between(state, 5, 80));
    }
    const int64_t kind = Between(state, 0, 9);
    const int64_t quiet_ms = kind < 3 ? Between(state, 20, 99)
                           : kind < 7 ? Between(state, 100, 1999)
                                      : Between(state, 2000, 4500);
    if (Between(state, 0, 4) == 0)
      timeline.refreshes.push_back(t + milliseconds(Between(state, 0, quiet_ms)));
    t += milliseconds(quiet_ms);
  }
  // Luôn kết thúc bằng một lần dừng hẳn để mọi dòng thời gian đều có khoảng làm nét trọn vẹn.
  timeline.changes.push_back(t);
  timeline.end = t + StillFrameRefresh::kSettleWindow + milliseconds(500);
  return timeline;
}

// Mô phỏng vòng capture: khung đổi đi ngay; khung cuối được gửi lại khi tới mốc của
// |policy|; luồng capture thức dậy trễ ngẫu nhiên tới kMaxWakeJitter.
std::vector<Delivery> Simulate(const Timeline& timeline, const Policy& policy, uint64_t seed) {
  uint64_t state = seed ^ 0xA5A5A5A5ull;
  std::vector<Delivery> out;
  TimePoint last_change{};
  TimePoint last_delivery{};
  bool refresh_pending = false;
  size_t change_index = 0;
  size_t refresh_index = 0;
  const TimePoint never = TimePoint::max();
  while (true) {
    const TimePoint next_change =
        change_index < timeline.changes.size() ? timeline.changes[change_index] : never;
    const TimePoint next_refresh =
        refresh_index < timeline.refreshes.size() ? timeline.refreshes[refresh_index] : never;
    const TimePoint due = out.empty() ? never
        : policy(last_change, last_delivery) + milliseconds(Between(state, 0, kMaxWakeJitter.count()));
    const TimePoint at = std::min({next_change, next_refresh, due});
    if (at == never || at > timeline.end) break;
    if (at == next_change) {
      last_change = last_delivery = at;
      refresh_pending = false;
      out.push_back({at, Delivery::kChange, at});
      ++change_index;
    } else if (at == next_refresh) {
      // Như RefreshStillFrame: chỉ dời mốc đổi; vòng capture tự gửi khi tới hạn.
      last_change = at;
      refresh_pending = true;
      ++refresh_index;
    } else {
      out.push_back({at, refresh_pending ? Delivery::kRefreshRepeat : Delivery::kRepeat, last_change});
      refresh_pending = false;
      last_delivery = at;
    }
  }
  return out;
}

struct Problems {
  std::vector<std::string> list;
  void Add(const std::string& message) { list.push_back(message); }
};

int64_t Ms(Clock::duration value) {
  return std::chrono::duration_cast<milliseconds>(value).count();
}

// Các tính chất mà mọi capturer theo chính sách phải giữ, kiểm trên một dòng thời gian.
Problems CheckProperties(const Timeline& timeline, const std::vector<Delivery>& deliveries) {
  using S = StillFrameRefresh;
  Problems problems;
  for (size_t i = 1; i < deliveries.size(); ++i) {
    const auto& previous = deliveries[i - 1];
    const auto& current = deliveries[i];
    const auto gap = current.at - previous.at;
    // Viewer vào muộn hay đang hồi phục không bao giờ chờ quá nhịp nghỉ.
    if (gap > S::kIdleInterval + kMaxWakeJitter)
      problems.Add("still gap " + std::to_string(Ms(gap)) + " ms");
    if (current.kind != Delivery::kRepeat) continue;
    // Bản lặp không dày hơn 10 khung/s, kể cả giữa lúc cuộn.
    if (gap < S::kSettleInterval)
      problems.Add("repeat only " + std::to_string(Ms(gap)) + " ms after the previous frame");
    // Hết khoảng làm nét thì về đúng nhịp nghỉ, không tốn băng thông.
    if (previous.at - current.last_change >= S::kSettleWindow && gap < S::kIdleInterval)
      problems.Add("idle repeat after " + std::to_string(Ms(gap)) + " ms");
  }
  // Sau mỗi lần dừng hẳn (đứng yên ít nhất 2 s), bộ mã hoá nhận đủ bản lặp để làm nét.
  for (size_t i = 0; i < timeline.changes.size(); ++i) {
    const TimePoint stop = timeline.changes[i];
    const TimePoint window_end = stop + kSharpenWindow;
    const bool quiet = i + 1 == timeline.changes.size() ? window_end <= timeline.end
                                                        : timeline.changes[i + 1] >= window_end;
    const bool refreshed = std::any_of(timeline.refreshes.begin(), timeline.refreshes.end(),
        [&](TimePoint at) { return at >= stop && at < window_end; });
    if (!quiet || refreshed) continue;
    const auto repeats = std::count_if(deliveries.begin(), deliveries.end(), [&](const Delivery& d) {
      return d.kind == Delivery::kRepeat && d.at > stop && d.at < window_end;
    });
    if (repeats < kMinSharpenRepeats || repeats > kMaxSharpenRepeats)
      problems.Add(std::to_string(repeats) + " repeats in the settle window after a stop");
  }
  // Viewer bỏ tạm dừng: khung đang giữ đi ngay rồi làm nét như sau một lần đổi.
  for (const TimePoint request : timeline.refreshes) {
    const auto first = std::find_if(deliveries.begin(), deliveries.end(),
                                    [&](const Delivery& d) { return d.at >= request; });
    if (first == deliveries.end()) continue;
    if (first->at - request > kMaxWakeJitter)
      problems.Add("refresh answered after " + std::to_string(Ms(first->at - request)) + " ms");
  }
  return problems;
}

bool SeededTimelines(int seeds) {
  bool ok = true;
  const Policy policy = [](TimePoint change, TimePoint delivery) {
    return StillFrameRefresh::NextRepeat(change, delivery);
  };
  for (int seed = 1; seed <= seeds; ++seed) {
    const auto timeline = MakeTimeline(static_cast<uint64_t>(seed));
    const auto problems = CheckProperties(timeline, Simulate(timeline, policy, seed)).list;
    for (size_t i = 0; i < problems.size() && i < 5; ++i)
      std::cerr << "seed " << seed << ": " << problems[i] << '\n';
    ok &= problems.empty();
  }
  return ok;
}

// Nhịp cũ (một bản sau 67 ms rồi mỗi giây một bản) để chữ mờ sau khi cuộn; các tính chất
// trên phải bắt được nó, nếu không thì phép kiểm không đủ chặt.
bool LegacyCadenceIsRejected() {
  const Policy legacy = [](TimePoint change, TimePoint delivery) {
    return delivery == change ? delivery + milliseconds(67) : delivery + std::chrono::seconds(1);
  };
  int rejected = 0;
  for (int seed = 1; seed <= 20; ++seed) {
    const auto timeline = MakeTimeline(static_cast<uint64_t>(seed));
    const auto problems = CheckProperties(timeline, Simulate(timeline, legacy, seed)).list;
    rejected += std::any_of(problems.begin(), problems.end(), [](const std::string& problem) {
      return problem.find("repeats in the settle window") != std::string::npos;
    }) ? 1 : 0;
  }
  return Expect(rejected == 20, "legacy 67 ms / 1 s cadence passed " + std::to_string(20 - rejected) +
                                    " of 20 timelines");
}

bool Contains(const std::string& source, const char* needle, const char* file) {
  return Expect(source.find(needle) != std::string::npos,
                std::string(file) + " lost: " + needle);
}

// Mỗi capturer gửi theo khung đổi phải dùng chính sách chung và nhận yêu cầu làm nét.
bool CapturersUsePolicy() {
  struct Wiring {
    const char* file;
    std::vector<const char*> needles;
  };
  const std::vector<Wiring> wiring = {
      {"apps/desktop/src/platform/windows/screen_capturer/screen_capturer_dxgi.cpp",
       {"StillFrameRefresh::NextRepeat(last_change, last_delivery)",
        "StillFrameRefresh::Interval(last_delivery - last_change)",
        "if (changed) last_change = last_delivery;", "still_refresh_requested_.exchange(false)"}},
      {"apps/desktop/src/platform/windows/screen_capturer/wgc_session_impl.cpp",
       {"StillFrameRefresh::NextRepeat(last_change_, now)", "void WgcSessionImpl::RefreshStillFrame()"}},
      {"apps/desktop/src/platform/windows/screen_capturer/wgc_plugin_entry.cpp",
       {"void CrossDeskRefreshWgcStillFrame("}},
      // Plugin WGC cũ không có export mới: lời gọi phải bỏ qua chứ không gọi slot vtable mới.
      {"apps/desktop/src/platform/windows/screen_capturer/wgc_plugin_capturer.h",
       {"GetProcAddress(module, \"CrossDeskRefreshWgcStillFrame\")", "if (still_refresh_fn_) still_refresh_fn_(impl_);"}},
      {"apps/desktop/src/platform/windows/screen_capturer/screen_capturer_win.cpp",
       {"if (impl_) impl_->RefreshStillFrame();"}},
      {"apps/desktop/src/platform/macos/screen_capturer/screen_capturer_sck_impl.mm",
       {"StillFrameRefresh::NextRepeat(last_change_, last_delivery_)", "last_change_ = last_delivery_;",
        "scheduleStillRefresh:session afterNanoseconds:0"}},
      {"apps/desktop/src/platform/macos/screen_capturer/screen_capturer_sck.cpp",
       {"screen_capturer_sck_impl_->RefreshStillFrame()"}},
      {"apps/desktop/src/platform/linux/screen_capturer/screen_capturer_wayland_pipewire.cpp",
       {"StillFrameRefresh::NextRepeat(last_change_, now)", "last_change_ = now;"}},
      {"apps/desktop/src/platform/linux/screen_capturer/screen_capturer_wayland.cpp",
       {"if (still_refresh_requested_.exchange(false)) RestartStillRefresh();"}},
      {"apps/desktop/src/platform/linux/screen_capturer/screen_capturer_linux.cpp",
       {"if (impl_) impl_->RefreshStillFrame();"}},
      {"apps/desktop/src/gui/features/devices/session_device_manager.cpp",
       {"screen_capturer_->RefreshStillFrame();"}},
      {"apps/desktop/src/gui/runtime/peer_data_callbacks.cpp",
       {"subscription->fps > 0 && previous && previous->fps == 0",
        "runtime->devices_.RequestStillFrameRefresh();"}},
  };
  bool ok = true;
  for (const auto& entry : wiring) {
    const std::string source = ReadSource(entry.file);
    if (!Expect(!source.empty(), std::string("cannot read ") + entry.file)) {
      ok = false;
      continue;
    }
    for (const char* needle : entry.needles) ok &= Contains(source, needle, entry.file);
  }
  // Slot vtable mới phải nằm cuối để plugin WGC đã build không lệch các slot cũ.
  const std::string base = ReadSource("apps/desktop/src/screen_capturer/screen_capturer.h");
  const auto health = base.find("virtual ScreenCaptureHealth GetCaptureHealth()");
  const auto refresh = base.find("virtual void RefreshStillFrame() {}");
  ok &= Expect(health != std::string::npos && refresh != std::string::npos && refresh > health &&
                   base.find("virtual", refresh + 1) == std::string::npos,
               "RefreshStillFrame must be the last virtual of ScreenCapturer");
  return ok;
}

// Thân một hàm, từ chữ ký tới dấu } đóng ở đầu dòng; rỗng nếu không thấy.
std::string FunctionBody(const std::string& source, const char* signature) {
  const auto start = source.find(signature);
  if (start == std::string::npos) return {};
  const auto end = source.find("\n}\n", start);
  return end == std::string::npos ? std::string{} : source.substr(start, end - start);
}

// Luồng thiết bị gọi RefreshStillFrame trong lúc luồng quản lý có thể đang Stop backend WGC
// (trở về từ secure desktop, nhận màn hình ảo). Nó chỉ được để lại yêu cầu; luồng sampling,
// thứ mà Stop chờ xong mới đổi danh sách phiên, mới chạm tới các phiên.
bool WgcRefreshStaysOnSamplingThread() {
  const char* file = "apps/desktop/src/platform/windows/screen_capturer/screen_capturer_wgc.cpp";
  const std::string source = ReadSource(file);
  if (!Expect(!source.empty(), std::string("cannot read ") + file)) return false;
  bool ok = true;
  const std::string entry = FunctionBody(source, "void ScreenCapturerWgc::RefreshStillFrame() {");
  ok &= Expect(entry.find("still_refresh_requested_.store(true);") != std::string::npos,
               "WGC RefreshStillFrame must only post a request");
  ok &= Expect(!entry.empty() && entry.find("sessions_") == std::string::npos &&
                   entry.find("running_") == std::string::npos &&
                   entry.find("paused_") == std::string::npos,
               "WGC RefreshStillFrame reads session state outside the sampling thread");
  const auto thread = source.find("sampling_thread_ = std::thread(");
  const auto take = source.find("still_refresh_requested_.exchange(false)", thread);
  const auto apply = source.find("session.session_->RefreshStillFrame();", thread);
  const auto sample = source.find("session.session_->Sample(fps, pointer_changed)", thread);
  ok &= Expect(thread != std::string::npos && take != std::string::npos && apply != std::string::npos &&
                   sample != std::string::npos && take < apply && apply < sample,
               "WGC sampling thread must take the refresh request before sampling the sessions");
  const char* session_file = "apps/desktop/src/platform/windows/screen_capturer/wgc_session_impl.cpp";
  const std::string session_body =
      FunctionBody(ReadSource(session_file), "void WgcSessionImpl::RefreshStillFrame() {");
  ok &= Expect(session_body.find("std::lock_guard<std::mutex> lock(lock_);") != std::string::npos &&
                   session_body.find("!is_running_ || is_paused_") != std::string::npos,
               "WgcSessionImpl::RefreshStillFrame must skip stopped or paused sessions under its lock");
  return ok;
}

}  // namespace

int main() {
  const bool long_mode = std::getenv("CROSSDESK_VERIFY_LONG") != nullptr;
  bool ok = PolicyValues();
  ok &= SeededTimelines(long_mode ? 500 : 40);
  ok &= LegacyCadenceIsRejected();
  ok &= CapturersUsePolicy();
  ok &= WgcRefreshStaysOnSamplingThread();
  if (!ok) return 1;
  std::cout << "still_frame_refresh_test passed\n";
  return 0;
}
