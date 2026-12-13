// Đo hình của các component dùng chung trong postcard_toggles.slint trên ảnh do renderer phần
// mềm vẽ, để mọi màn hình dùng chúng giữ cùng một kích thước và cùng một họ bán kính:
// - PostcardSwitch: track cỡ ControlSize.switch-width x switch-height, thumb lùi đều `inset`
//   (Border.thin + Space.xxs) ở cả bốn phía nên đồng tâm với track, nằm bên phải khi bật.
// - PostcardCheckbox: ô vuông cỡ ControlSize.check.
// Segmented control có probe riêng (slint_segmented_probe.h); nút đo trong test của từng màn hình
// vì chiều cao nút phụ thuộc hàng chứa nó.
#pragma once

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "slint_layout_test_support.h"

namespace component_probe {

using crossdesk::layout_test::Check;
using crossdesk::layout_test::ScaledWindow;

// Cùng giá trị với design_tokens.slint (ControlSize.switch-*, ControlSize.check, Border.thin +
// Space.xxs), đơn vị canvas.
constexpr float kSwitchWidth = 36.0f;
constexpr float kSwitchHeight = 20.0f;
constexpr float kSwitchInset = 3.0f;
constexpr float kCheckSize = 18.0f;

// Sai số cho phép, đơn vị canvas, cộng thêm 1 pixel vật lý: mép khử răng cưa ở scale lẻ pha với
// nền nên có thể lọt khỏi predicate màu ở mỗi phía.
constexpr float kTolerance = 1.5f;

using Predicate = bool (*)(const slint::Rgb8Pixel&);

struct Run {
  int begin = 0;
  int end = 0;  // bao gồm cả end
  int Length() const { return end - begin + 1; }
};

inline std::vector<Run> RowRuns(const ScaledWindow& screen, int y, int x0, int x1,
                                Predicate predicate) {
  std::vector<Run> runs;
  for (int x = x0; x <= x1;) {
    if (!predicate(screen.At(x, y))) {
      ++x;
      continue;
    }
    Run run{x, x};
    while (x <= x1 && predicate(screen.At(x, y))) run.end = x++;
    runs.push_back(run);
  }
  return runs;
}

inline bool Near(float measured_px, float expected, float unit) {
  return std::fabs(measured_px - expected * unit) <= kTolerance * unit + 1.0f;
}

// Đổi số đo pixel vật lý sang đơn vị canvas, một chữ số thập phân, cho thông báo lỗi.
inline std::string Canvas(float measured_px, float unit) {
  char text[16];
  std::snprintf(text, sizeof(text), "%.1f", measured_px / unit);
  return text;
}

// Kiểm một công tắc có hàng giữa center_y (pixel vật lý) nằm trong [scan_left, scan_right] và
// không có gì cùng màu track ở hai bên. track là predicate màu track ở trạng thái đang vẽ (bật,
// tắt hay bị khoá), checked là trạng thái test vừa đặt.
inline bool VerifySwitch(const ScaledWindow& screen, float unit, const std::string& where,
                         int scan_left, int scan_right, int center_y, bool checked,
                         Predicate track) {
  const auto runs = RowRuns(screen, center_y, scan_left, scan_right, track);
  // Thumb cắt hàng giữa track thành hai đoạn; đoạn ngắn hơn là phần lùi ở phía thumb.
  if (!Check(runs.size() == 2, where + ": the switch row must show the track split by its thumb (" +
                                   std::to_string(runs.size()) + " track runs)"))
    return false;
  const Run& left = runs.front();
  const Run& right = runs.back();
  const float width = float(right.end - left.begin + 1);
  const Run thumb{left.end + 1, right.begin - 1};
  const float outer = float(checked ? right.Length() : left.Length());
  bool ok = Check(Near(width, kSwitchWidth, unit),
                  where + ": the switch track must be " + std::to_string(int(kSwitchWidth)) +
                      "px wide (got " + Canvas(width, unit) + ")");
  ok &= Check(Near(float(thumb.Length()), kSwitchHeight - 2 * kSwitchInset, unit),
              where + ": the switch thumb must be " +
                  std::to_string(int(kSwitchHeight - 2 * kSwitchInset)) + "px wide (got " +
                  Canvas(float(thumb.Length()), unit) + ")");
  ok &= Check(Near(outer, kSwitchInset, unit),
              where + ": the switch thumb must sit " + std::to_string(int(kSwitchInset)) +
                  "px from the " + (checked ? "right" : "left") + " end (got " +
                  Canvas(outer, unit) + ")");

  // Theo chiều dọc qua tâm thumb: track phía trên và phía dưới thumb dày bằng nhau và bằng
  // khoảng lùi ngang, tổng chiều cao bằng ControlSize.switch-height.
  const int column = (thumb.begin + thumb.end) / 2;
  int thumb_top = center_y, thumb_bottom = center_y;
  while (thumb_top > 0 && !track(screen.At(column, thumb_top - 1))) --thumb_top;
  while (thumb_bottom + 1 < int(screen.extent.height) &&
         !track(screen.At(column, thumb_bottom + 1)))
    ++thumb_bottom;
  int track_top = thumb_top, track_bottom = thumb_bottom;
  while (track_top > 0 && track(screen.At(column, track_top - 1))) --track_top;
  while (track_bottom + 1 < int(screen.extent.height) && track(screen.At(column, track_bottom + 1)))
    ++track_bottom;
  const float height = float(track_bottom - track_top + 1);
  const float above = float(thumb_top - track_top);
  const float below = float(track_bottom - thumb_bottom);
  ok &= Check(Near(height, kSwitchHeight, unit),
              where + ": the switch track must be " + std::to_string(int(kSwitchHeight)) +
                  "px tall (got " + Canvas(height, unit) + ")");
  // Mỗi phía được sai số của Near, nhưng hai phía còn phải gần nhau: thumb lệch 2px lên trên
  // (lề 1px và 5px) vẫn lọt sai số từng phía ở 100%, nên so thêm hiệu của chúng, cho phép tối
  // đa một đơn vị canvas cộng một pixel vật lý do khử răng cưa ở mỗi mép.
  ok &= Check(Near(above, kSwitchInset, unit) && Near(below, kSwitchInset, unit) &&
                  std::fabs(above - below) <= unit + 1.0f,
              where + ": the switch thumb must be inset evenly above and below (got " +
                  Canvas(above, unit) + " and " + Canvas(below, unit) + ")");
  return ok;
}

// Kiểm cỡ ô của một hộp kiểm đã dò được (pixel vật lý, bao gồm cả hai mép).
inline bool VerifyCheckboxSize(float unit, const std::string& where, int x0, int y0, int x1,
                               int y1) {
  const float width = float(x1 - x0 + 1);
  const float height = float(y1 - y0 + 1);
  return Check(Near(width, kCheckSize, unit) && Near(height, kCheckSize, unit),
               where + ": the checkbox must be a " + std::to_string(int(kCheckSize)) +
                   "px square (got " + Canvas(width, unit) + " x " + Canvas(height, unit) + ")");
}

}  // namespace component_probe
