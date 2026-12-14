#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "rendering/session_viewport.h"

// Kiểm tra phần giới hạn hình theo cửa sổ phiên: không thiếu pixel cho vùng nào đang hiện, không
// phóng to, có tiết kiệm thật khi cửa sổ nhỏ, và không bắt host dựng lại bộ mã hoá vô ích.

namespace {

using namespace crossdesk::session_viewport;
using crossdesk::DisplayResolutionInfo;
using crossdesk::PreviewSubscription;
using std::chrono::milliseconds;

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::string(value) == "1";
}

std::string Text(Size size) { return std::to_string(size.width) + "x" + std::to_string(size.height); }

std::string Text(const std::vector<View>& views) {
  std::string text;
  for (const auto& view : views) text += " [" + Text(view.source) + " in " + Text(view.area) + "]";
  return text;
}

// Bản viết lại độc lập của FitVideoResolution trong MiniRTC (host chạy đúng phép tính này); test
// của các máy khác không có mã nguồn submodule nên không include thẳng được.
std::pair<int, int> HostStream(Size source, Size bound) {
  int max_width = 16384, max_height = 16384;
  if (bound.width > 0 && bound.height > 0) {
    max_width = std::min(max_width, bound.width);
    max_height = std::min(max_height, bound.height);
  }
  double scale = std::min({1.0, double(max_width) / source.width, double(max_height) / source.height});
  const double pixels = double(source.width) * source.height;
  if (pixels > 3840.0 * 2160.0) scale = std::min(scale, std::sqrt(3840.0 * 2160.0 / pixels));
  return {std::max(2, int(source.width * scale) & ~1), std::max(2, int(source.height * scale) & ~1)};
}

const std::vector<Size> kSources{{1024, 768},  {1280, 720},  {1280, 800},  {1366, 768},  {1440, 900},
                                 {1600, 1200}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440},
                                 {2880, 1800}, {3024, 1964}, {3440, 1440}, {3840, 2160}, {5120, 1440},
                                 {5120, 2880}, {1080, 1920}, {2160, 3840}};

struct Random {
  std::mt19937 engine;
  explicit Random(uint32_t seed) : engine(seed) {}
  int Int(int low, int high) { return std::uniform_int_distribution<int>(low, high)(engine); }
  bool Chance(int percent) { return Int(1, 100) <= percent; }
  Size Area() {
    // Cửa sổ thật: cạnh logic bất kỳ nhân với tỷ lệ 100%..300% của màn hình viewer.
    static const float scales[] = {1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 3.0f};
    return Size::Viewport(float(Int(20, 2600)), float(Int(10, 1500)), scales[Int(0, 5)]);
  }
  View Any() {
    View view{Area(), kSources[Int(0, int(kSources.size()) - 1)]};
    if (Chance(10)) view.source = {Int(2, 8000), Int(2, 8000)};
    if (Chance(15)) view.source = {};
    if (Chance(15)) view.area = {};
    return view;
  }
  std::vector<View> Views() {
    std::vector<View> views(Int(1, 4));
    for (auto& view : views) view = Any();
    return views;
  }
};

// Với một giới hạn, mọi vùng đang hiện phải nhận đủ pixel: bằng khung gốc, hoặc bằng số pixel mà
// vùng đó vẽ ra. Presenter vẽ hình với cạnh chẵn nên cạnh lẻ của vùng được tính xuống số chẵn.
bool CheckBound(const std::vector<View>& views, Size bound, const std::string& where) {
  bool ok = Expect(PreviewSubscription::ValidResolution(bound.width, bound.height),
                   where + ": the host would reject bound " + Text(bound) + Text(views));
  for (const auto& view : views) {
    if (!Known(view.area)) continue;
    // Vùng chưa rõ nguồn: thử với mọi cỡ nguồn thường gặp.
    for (const auto& source : Known(view.source) ? std::vector<Size>{view.source} : kSources) {
      const auto [width, height] = HostStream(source, bound);
      const auto [full_width, full_height] = HostStream(source, {});
      ok &= Expect(width <= source.width && height <= source.height,
                   where + ": the stream was upscaled for" + Text(views));
      const double shown = std::min({1.0, double(view.area.width & ~1) / source.width,
                                     double(view.area.height & ~1) / source.height});
      const int need_width = std::min(full_width, int(std::floor(source.width * shown + 1e-6)) & ~1);
      const int need_height = std::min(full_height, int(std::floor(source.height * shown + 1e-6)) & ~1);
      ok &= Expect(width >= need_width && height >= need_height,
                   where + ": " + Text({width, height}) + " is fewer pixels than the window shows, " +
                       Text({need_width, need_height}) + ", bound " + Text(bound) + Text(views));
    }
  }
  return ok;
}

bool Examples() {
  bool ok = true;
  // Host 4K, cửa sổ 1280x720 ở 100%: luồng đúng 1280x720, bằng 1/9 số pixel.
  const std::vector<View> small{{{1280, 720}, {3840, 2160}}};
  ok &= Expect(Bound(small) && HostStream({3840, 2160}, *Bound(small)) == std::pair(1280, 720),
               "a 1280x720 window must receive exactly 1280x720 pixels of a 4K host");
  // Cùng cửa sổ đó trên màn hình Retina có gấp đôi pixel vật lý.
  const std::vector<View> retina{{Size::Viewport(1280, 720, 2), {3840, 2160}}};
  ok &= Expect(Bound(retina) && HostStream({3840, 2160}, *Bound(retina)) == std::pair(2560, 1440),
               "a Retina window must receive its physical pixels");
  // Toàn màn hình 4K và cửa sổ lớn hơn host: không giới hạn.
  for (const Size area : {Size{3840, 2160}, Size{5120, 2880}, Size{3500, 1970}})
    ok &= Expect(Bound({{area, {3840, 2160}}}) == Size{}, "no bound is needed at " + Text(area));
  ok &= Expect(Bound({{{1920, 1080}, {1280, 720}}}) == Size{}, "a small host must not be limited or upscaled");
  // Màn hình riêng đang mở lớn hơn cửa sổ chính: giới hạn đủ cho cửa sổ lớn hơn.
  const std::vector<View> two{{{960, 540}, {3840, 2160}}, {{1920, 1080}, {3840, 2160}}};
  ok &= Expect(Bound(two) && HostStream({3840, 2160}, *Bound(two)) == std::pair(1920, 1080),
               "the bound must fit the largest window of the session");
  // Hai cửa sổ có viền đen ngược hướng nhau: mỗi cửa sổ chỉ vẽ hình 800x450, viền không được tính.
  const std::vector<View> letterboxed{{{1280, 450}, {3840, 2160}}, {{800, 900}, {3840, 2160}}};
  ok &= Expect(Bound(letterboxed) && HostStream({3840, 2160}, *Bound(letterboxed)) == std::pair(800, 450),
               "letterbox margins must not ask for pixels nobody sees");
  // Cạnh thứ hai ra đúng số nguyên (900 * 392 / 1440 = 245): sai số dấu phẩy động không được làm hụt pixel.
  ok &= CheckBound({{{392, 942}, {1440, 900}}}, *Bound({{{392, 942}, {1440, 900}}}), "exact letterbox");
  ok &= CheckBound({{{3506, 738}, {3440, 1440}}}, *Bound({{{3506, 738}, {3440, 1440}}}), "exact pillarbox");
  // Cửa sổ thu rất bé: không xin khung nhỏ tới mức bộ mã hoá phần cứng từ chối.
  const std::vector<View> tiny{{{40, 20}, {3840, 2160}}};
  ok &= Expect(Bound(tiny) && HostStream({3840, 2160}, *Bound(tiny)) == std::pair(320, 180),
               "a tiny window must still ask for a size hardware encoders accept");
  ok &= Expect(!Bound({}) && !Bound({{{}, {3840, 2160}}}), "hidden windows must not produce a bound");
  return ok;
}

bool Sources() {
  DisplayResolutionInfo info;
  info.current = {1512, 982};
  bool ok = Expect(SourceSize(&info, {1512, 982}, true, false) == Size{},
                   "macOS points must not be taken for pixels");
  info.pixel_size = crossdesk::DisplayResolution{3024, 1964};
  ok &= Expect(SourceSize(&info, {1512, 982}, true, false) == Size{3024, 1964}, "macOS reports its pixel size");
  info.pixel_size.reset();
  ok &= Expect(SourceSize(&info, {1, 1}, false, true) == Size{1512, 982}, "the current mode is the source size");
  ok &= Expect(SourceSize(nullptr, {1920, 1080}, false, true) == Size{1920, 1080},
               "the Windows display list is in physical pixels");
  ok &= Expect(SourceSize(nullptr, {1920, 1080}, false, false) == Size{}, "an unknown host has no known source");
  return ok;
}

// Peer cũ: tin gửi đi phải giống hệt trước khi có tính năng này.
bool OldHost() {
  auto demand = PreviewSubscription::Interactive(1, 60, 2, true);
  demand.request_id = 7;
  const auto before = demand.ToJson().dump();
  ApplyBound(demand, false, {1281, 721});
  bool ok = Expect(demand.ToJson().dump() == before, "an old host must receive the unchanged v1 message");
  ApplyBound(demand, true, {1281, 721});
  const auto parsed = PreviewSubscription::Parse(demand.ToJson());
  ok &= Expect(parsed && parsed->version == 2 && parsed->width == 1281 && parsed->height == 721,
               "a current host must parse the bound");
  ApplyBound(demand, true, {});
  const auto cleared = PreviewSubscription::Parse(demand.ToJson());
  ok &= Expect(cleared && cleared->width == 0 && cleared->height == 0, "0x0 must remove the bound");
  return ok;
}

bool BoundProperties(uint32_t seed) {
  Random random(seed);
  const auto views = random.Views();
  const auto bound = Bound(views);
  const bool visible = std::any_of(views.begin(), views.end(), [](const View& view) { return Known(view.area); });
  const auto where = "seed " + std::to_string(seed);
  bool ok = Expect(bound.has_value() == visible, where + ": bound must exist exactly when something is visible");
  if (!bound) return ok;
  ok &= CheckBound(views, *bound, where);
  // Hộp không được lớn hơn hình lớn nhất đang vẽ: so với luồng mà từng cửa sổ một mình sẽ nhận.
  const bool sources_known = std::all_of(views.begin(), views.end(), [](const View& view) {
    return !Known(view.area) || Known(view.source);
  });
  if (sources_known && !(*bound == Size{})) {
    Size largest{320, 180};
    for (const auto& view : views) {
      if (!Known(view.area)) continue;
      const bool full = StreamScale(view.source, view.area) >= kFullSourceScale * StreamScale(view.source, {});
      const auto [width, height] = HostStream(view.source, full ? Size{} : view.area);
      largest = {std::max(largest.width, width), std::max(largest.height, height)};
    }
    ok &= Expect(bound->width <= largest.width + 3 && bound->height <= largest.height + 3,
                 where + ": bound " + Text(*bound) + " is larger than any picture shown, " + Text(largest) +
                     Text(views));
  }
  // Một cửa sổ nhỏ hơn hẳn khung gốc thì luồng phải khớp đúng vùng vẽ, không gửi dư.
  if (views.size() == 1 && Known(views[0].source) &&
      StreamScale(views[0].source, views[0].area) < kFullSourceScale * StreamScale(views[0].source, {})) {
    const auto [width, height] = HostStream(views[0].source, *bound);
    ok &= Expect(width <= std::max(views[0].area.width, 320) && height <= std::max(views[0].area.height, 180),
                 where + ": the stream is larger than the only window" + Text(views));
  }
  return ok;
}

// Chuỗi thao tác ngẫu nhiên: kéo mép cửa sổ, mở và đóng màn hình riêng, thu nhỏ, đổi màn hình,
// host đổi độ phân giải, nối lại.
bool LimiterPermutation(uint32_t seed) {
  Random random(seed);
  Limiter limiter;
  auto now = Limiter::Clock::time_point{} + milliseconds(1000);
  const auto where = "limiter seed " + std::to_string(seed);
  std::vector<View> views = random.Views();
  auto applied = limiter.Update(views, now, true);
  bool ok = true;
  for (int step = 0; step < 30 && ok; ++step) {
    now += milliseconds(random.Int(1, 120));
    switch (random.Int(0, 5)) {
      case 0: {  // Kéo mép: mỗi 16 ms một cỡ khác; không được gửi gì trong lúc kéo.
        auto& view = views[random.Int(0, int(views.size()) - 1)];
        view.area = {random.Int(400, 900), random.Int(300, 700)};
        applied = limiter.Update(views, now);
        for (int frame = 0; frame < 40; ++frame) {
          now += milliseconds(16);
          view.area.width += 3;
          view.area.height += 2;
          const auto next = limiter.Update(views, now);
          const bool moving = !SameStreams(views, next, applied);
          // Cỡ muốn gửi đứng yên khi cạnh đang kéo không phải cạnh lớn nhất; lúc đó đổi là hợp lệ.
          if (moving) ok &= Expect(Bound(views) && SameStreams(views, next, *Bound(views)),
                                   where + ": a stale bound was sent while dragging");
          applied = next;
        }
        break;
      }
      case 1: views = random.Views(); break;
      case 2: for (auto& view : views) view.area = {}; break;
      case 3: views[random.Int(0, int(views.size()) - 1)].source = random.Any().source; break;
      case 4: views.push_back(random.Any()); break;
      case 5: {
        const bool visible = Bound(views).has_value();
        const auto next = limiter.Update(views, now, true);
        ok &= Expect(next == Bound(views).value_or(applied),
                     where + ": reconnecting must apply the current bound at once");
        if (!visible) ok &= Expect(next == applied, where + ": a hidden session must keep its bound");
        applied = next;
        break;
      }
    }
    // Đứng yên đủ lâu thì phải tới đúng giới hạn, và sau đó không đổi nữa.
    if (random.Chance(60)) {
      const bool visible = Bound(views).has_value();
      const auto before = applied;
      for (int tick = 0; tick < 24; ++tick, now += milliseconds(50)) applied = limiter.Update(views, now);
      if (!visible) ok &= Expect(applied == before, where + ": hiding the session changed its bound");
      else ok &= CheckBound(views, applied, where) &&
                 Expect(SameStreams(views, applied, *Bound(views)), where + ": the bound did not settle");
      const auto settled = applied;
      for (int tick = 0; tick < 24; ++tick, now += milliseconds(50)) applied = limiter.Update(views, now);
      ok &= Expect(applied == settled, where + ": the bound kept changing with nothing happening");
    }
  }
  return ok;
}

bool DragSendsOnce() {
  Limiter limiter;
  auto now = Limiter::Clock::time_point{} + milliseconds(1000);
  std::vector<View> views{{{1600, 900}, {3840, 2160}}};
  auto applied = limiter.Update(views, now, true);
  int changes = 0;
  const auto run = [&](int ticks, int dx, int dy) {
    for (int tick = 0; tick < ticks; ++tick) {
      now += milliseconds(16);
      views[0].area.width += dx;
      views[0].area.height += dy;
      const auto next = limiter.Update(views, now);
      changes += !(next == applied);
      applied = next;
    }
  };
  run(100, -8, -4);
  bool ok = Expect(changes == 0, "dragging the window edge must not reconfigure the host");
  run(200, 0, 0);
  ok &= Expect(changes == 1, "the new size must be sent once after the drag");
  // Kéo cạnh không quyết định cỡ hình (thêm viền đen): luồng không đổi nên không gửi gì.
  changes = 0;
  run(60, 5, 0);
  run(200, 0, 0);
  const auto wide = changes;
  run(60, 5, 0);
  run(200, 0, 0);
  ok &= Expect(changes == wide, "widening the letterbox must not reconfigure the host");
  return ok;
}

}  // namespace

int main() {
  bool ok = Examples();
  ok &= Sources();
  ok &= OldHost();
  ok &= DragSendsOnce();
  const uint32_t seeds = LongMode() ? 200000 : 4000;
  int failures = 0;
  for (uint32_t seed = 1; seed <= seeds && failures < 5; ++seed) {
    if (!BoundProperties(seed)) ++failures;
    if (seed % 8 == 0 && !LimiterPermutation(seed)) ++failures;
  }
  if (!ok || failures) return 1;
  std::cout << "session_viewport_test passed\n";
  return 0;
}
