// Đo segmented control dùng chung (PostcardSegmented trong postcard_controls.slint) trên ảnh do
// renderer phần mềm vẽ. Mọi chỗ chọn một trong hai của giao diện (ID/IP trên thanh công cụ,
// Outgoing/Incoming của Recent Devices, tab của Settings) đều là component này, nên một phép đo
// giữ cho chúng cùng một hình: viền xám mảnh, khối màu nhấn lùi vào đều 3px ở cả bốn cạnh và
// chiếm đúng một nửa, nhãn của mỗi nửa nằm gọn trong nửa đó.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "slint_layout_test_support.h"

namespace segmented_probe {

using crossdesk::layout_test::Check;
using crossdesk::layout_test::ScaledWindow;

// Khối màu nhấn lùi vào so với mép ngoài: viền 1px cộng khoảng hở 2px (Border.thin + Space.xxs).
constexpr float kInset = 3.0f;
// Khoảng trống tối thiểu giữa chữ và mép ô chứa nó, đơn vị canvas.
constexpr float kLabelMargin = 8.0f;
// Sai số cho phép khi so khoảng cách, đơn vị canvas (pixel pha trộn ở scale lẻ).
constexpr float kTolerance = 1.5f;

inline bool Accent(const slint::Rgb8Pixel& pixel) {
  return pixel.r > 150 && pixel.r - pixel.g > 80 && pixel.g - pixel.b > 10;
}

// Viền xám trung tính (#8f9088) và pixel pha trộn của nó với nền kem.
inline bool Border(const slint::Rgb8Pixel& pixel) {
  const int r = pixel.r, g = pixel.g, b = pixel.b;
  return r < 215 && std::abs(r - g) < 24 && std::abs(g - b) < 24 && std::abs(r - b) < 24;
}

inline bool Differs(const slint::Rgb8Pixel& pixel, const slint::Rgb8Pixel& background) {
  return std::abs(int(pixel.r) - int(background.r)) + std::abs(int(pixel.g) - int(background.g)) +
             std::abs(int(pixel.b) - int(background.b)) >
         90;
}

struct Run {
  int begin = 0;
  int end = 0;  // bao gồm cả end
};

inline std::vector<Run> Runs(const ScaledWindow& screen, int y, int x0, int x1,
                             bool (*predicate)(const slint::Rgb8Pixel&)) {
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

// Nhãn trong ô [x0, x1] x [y0, y1] (pixel vật lý) phải hiện và cách hai mép trái, phải của ô ít
// nhất kLabelMargin. Màu nền lấy ở giữa ô, trên hàng background_y.
inline bool LabelInside(const ScaledWindow& screen, float unit, const std::string& where, int x0,
                        int x1, int y0, int y1, int background_y) {
  const auto background = screen.At((x0 + x1) / 2, background_y);
  const int edge = int(std::ceil(unit));
  int left = -1, right = -1;
  for (int y = y0; y <= y1; ++y)
    for (int x = x0 + edge; x <= x1 - edge; ++x)
      if (Differs(screen.At(x, y), background)) {
        if (left < 0 || x < left) left = x;
        if (x > right) right = x;
      }
  if (!Check(left >= 0, where + ": the label must be visible")) return false;
  const float left_gap = (left - x0) / unit;
  const float right_gap = (x1 - right) / unit;
  return Check(left_gap >= kLabelMargin && right_gap >= kLabelMargin,
               where + ": the label must keep " + std::to_string(int(kLabelMargin)) +
                   "px clear of both edges of its half (left " + std::to_string(left_gap) +
                   ", right " + std::to_string(right_gap) + ")");
}

// Kiểm một segmented control cao từ hàng top tới hàng bottom (pixel vật lý, tính cả viền), nằm
// đâu đó trong [scan_left, scan_right] trên một nền không có viền xám nào khác. selected là chỉ
// số nửa đang chọn (0: trái, 1: phải) theo trạng thái mà test vừa đặt.
inline bool Verify(const ScaledWindow& screen, float unit, const std::string& where, int scan_left,
                   int scan_right, int top, int bottom, int selected) {
  // Hàng nằm trong khoảng hở giữa viền trên và khối màu nhấn: chỉ có hai viền dọc của thanh.
  const int gap_row = top + int(std::lround(2.0f * unit));
  const auto borders = Runs(screen, gap_row, scan_left, scan_right, Border);
  if (!Check(borders.size() >= 2,
             where + ": expected the left and right borders of the segmented control")) {
    return false;
  }
  const int left = borders.front().begin;
  const int right = borders.back().end;
  // Hàng ngay dưới khoảng hở, trên chữ: khối màu nhấn là đoạn màu nhấn rộng nhất.
  const int fill_row = top + int(std::lround((kInset + 1.0f) * unit));
  Run thumb{};
  for (const auto& run : Runs(screen, fill_row, left, right, Accent))
    if (run.end - run.begin > thumb.end - thumb.begin) thumb = run;
  const float track = (right - left + 1) / unit;
  const float thumb_width = (thumb.end - thumb.begin + 1) / unit;
  if (!Check(thumb_width >= 0.3f * track,
             where + ": the selected half must be filled with the accent color")) {
    return false;
  }
  bool ok = true;
  const int middle = (left + right + 1) / 2;
  const bool thumb_on_left = (thumb.begin + thumb.end) / 2 < middle;
  ok &= Check(thumb_on_left == (selected == 0),
              where + ": the accent block must cover the selected half");
  // Khối chiếm đúng một nửa: mép trong của nó nằm ở giữa thanh.
  const int inner_edge = thumb_on_left ? thumb.end + 1 : thumb.begin;
  ok &= Check(std::abs(inner_edge - middle) / unit <= kTolerance,
              where + ": the accent block must end at the middle of the track (off by " +
                  std::to_string((inner_edge - middle) / unit) + "px)");
  // Khoảng lùi ở phía ngoài, phía trên và phía dưới, đo ở cột cách mép khối 2px (trước chữ).
  const float outer = (thumb_on_left ? thumb.begin - left : right - thumb.end) / unit;
  const int column = thumb_on_left ? thumb.begin + int(std::ceil(2 * unit))
                                   : thumb.end - int(std::ceil(2 * unit));
  int fill_top = -1, fill_bottom = -1;
  for (int y = top; y <= bottom; ++y)
    if (Accent(screen.At(column, y))) {
      if (fill_top < 0) fill_top = y;
      fill_bottom = y;
    }
  const float above = (fill_top - top) / unit;
  const float below = (bottom - fill_bottom) / unit;
  ok &= Check(fill_top >= 0 && std::fabs(above - kInset) <= kTolerance &&
                  std::fabs(below - kInset) <= kTolerance &&
                  std::fabs(outer - kInset) <= kTolerance,
              where + ": the accent block must be inset " + std::to_string(int(kInset)) +
                  "px on every side (top " + std::to_string(above) + ", bottom " +
                  std::to_string(below) + ", side " + std::to_string(outer) + ")");
  // Nhãn nửa đang chọn đo trong chính khối màu nhấn (chừa 1px pha trộn ở mép trên, dưới); nhãn
  // nửa còn lại đo trong phần thanh còn lại, từ mép trong của khối tới viền.
  const int text_top = fill_top + int(std::ceil(unit));
  const int text_bottom = fill_bottom - int(std::ceil(unit));
  ok &= LabelInside(screen, unit, where + " selected half", thumb.begin, thumb.end, text_top,
                    text_bottom, fill_row);
  const int other_left = thumb_on_left ? thumb.end + 1 : left + int(std::ceil(unit));
  const int other_right = thumb_on_left ? right - int(std::ceil(unit)) : thumb.begin - 1;
  ok &= LabelInside(screen, unit, where + " other half", other_left, other_right, text_top,
                    text_bottom, fill_row);
  return ok;
}

}  // namespace segmented_probe
