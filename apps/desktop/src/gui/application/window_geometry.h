/*
 * @Author: DI JUNKUN
 * @Date: 2026-09-04
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _WINDOW_GEOMETRY_H_
#define _WINDOW_GEOMETRY_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

namespace crossdesk::window_geometry {

struct PhysicalRect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
};

struct PhysicalSize {
  int width = 0;
  int height = 0;
};

struct PhysicalPosition {
  int x = 0;
  int y = 0;
};

constexpr PhysicalPosition CenteredPosition(const PhysicalRect& bounds,
                                            const PhysicalSize& size) {
  return {
      bounds.x + (bounds.width - std::min(bounds.width, size.width)) / 2,
      bounds.y + (bounds.height - std::min(bounds.height, size.height)) / 2,
  };
}

constexpr PhysicalPosition BottomRightPosition(const PhysicalRect& bounds,
                                               const PhysicalSize& size) {
  return {
      bounds.x + std::max(0, bounds.width - size.width),
      bounds.y + std::max(0, bounds.height - size.height),
  };
}

// Do fork sở hữu: tỷ lệ (kMinFitScale đến 1) để canvas Postcard cố định vừa
// trong vùng làm việc của màn hình. Mọi giá trị là đơn vị logic (không phụ thuộc
// DPI); frame_* là chỗ khung cửa sổ và thanh tiêu đề gốc chiếm. Sàn chỉ chặn đầu
// vào suy biến: màn hình nhỏ nhất được hỗ trợ (1280x720 ở 200%, vùng làm việc
// khoảng 640x336) cần tỷ lệ khoảng 0.45 cho canvas 960x650.
inline constexpr float kMinFitScale = 0.25f;

inline float FitScale(float usable_width, float usable_height, float frame_width,
                      float frame_height, float design_width,
                      float design_height, float min_scale = kMinFitScale) {
  if (!std::isfinite(usable_width) || !std::isfinite(usable_height) ||
      usable_width <= 0.0f || usable_height <= 0.0f || design_width <= 0.0f ||
      design_height <= 0.0f) {
    return 1.0f;
  }
  const float fit =
      std::min((usable_width - frame_width) / design_width,
               (usable_height - frame_height) / design_height);
  return std::clamp(fit, min_scale, 1.0f);
}

// Do fork sở hữu: số đơn vị desktop của SDL trên một đơn vị logic của Slint.
// Vị trí đã lưu là đơn vị logic (từ v1.7.10). Desktop SDL trên macOS tính bằng
// point của AppKit, trùng đơn vị logic. Nền khác tính bằng pixel của SDL:
// Windows và X11 có pixel_density 1 nên tỷ lệ bằng scale của cửa sổ, Wayland
// tính bằng point (pixel_density bằng scale) nên ra 1. Scale dưới 1 hoặc hỏng
// được làm tròn lên 1 như gallery::WindowState.
inline float DesktopScale(bool desktop_in_points, float logical_scale,
                          float pixel_density) {
  if (desktop_in_points) return 1.0f;
  if (!(pixel_density > 0.0f) || !std::isfinite(pixel_density))
    pixel_density = 1.0f;
  if (!(logical_scale >= 1.0f) || !std::isfinite(logical_scale))
    logical_scale = 1.0f;
  const float scale = logical_scale / pixel_density;
  return scale > 0.0f && std::isfinite(scale) ? scale : 1.0f;
}

// Do fork sở hữu: đặt cửa sổ vừa vùng làm việc (trừ menu bar, taskbar, dock)
// của một màn hình. Tọa độ desktop là đơn vị của SDL: point trên macOS, pixel
// vật lý trên Windows và Linux; kích thước client và khung là đơn vị logic.
struct Point {
  float x = 0;
  float y = 0;
};

struct Size {
  float width = 0;
  float height = 0;
};

struct Rect {
  float x = 0;
  float y = 0;
  float width = 0;
  float height = 0;
};

struct WorkArea {
  Rect bounds;          // Vùng làm việc, đơn vị desktop.
  float scale = 1.0f;   // Số đơn vị desktop trên một đơn vị logic.
  bool primary = false;
};

struct PlacementRequest {
  Size client;      // Kích thước client mong muốn, logic.
  Size min_client;  // Không co client dưới mức này (min-size của cửa sổ), logic.
  Size frame;       // Phần khung gốc cộng vào client (trái+phải, trên+dưới), logic.
  // Góc trên trái của khung ngoài đã lưu hoặc hiện tại, logic.
  std::optional<Point> position;
  // Tỷ lệ desktop của cửa sổ khi đã biết; trống thì dùng tỷ lệ của từng vùng
  // (trước khi cửa sổ gốc tồn tại).
  std::optional<float> scale;
  // Vùng để căn giữa khi không có vị trí hợp lệ; trống thì dùng màn hình chính.
  std::optional<std::size_t> fallback_area;
};

struct Placement {
  std::size_t area = 0;
  Point position;  // Góc trên trái khung ngoài, đơn vị desktop (đã làm tròn).
  Size client;     // Kích thước client, logic.
  float scale = 1.0f;
  bool clamped = false;  // Client bị thu nhỏ để vừa vùng làm việc.
};

inline float OverlapArea(const Rect& a, const Rect& b) {
  const float width =
      std::min(a.x + a.width, b.x + b.width) - std::max(a.x, b.x);
  const float height =
      std::min(a.y + a.height, b.y + b.height) - std::max(a.y, b.y);
  return width > 0 && height > 0 ? width * height : 0.0f;
}

inline bool ValidArea(const WorkArea& area) {
  return std::isfinite(area.bounds.x) && std::isfinite(area.bounds.y) &&
         area.bounds.width > 0 && area.bounds.height > 0 &&
         std::isfinite(area.bounds.width) &&
         std::isfinite(area.bounds.height) && area.scale > 0 &&
         std::isfinite(area.scale);
}

// Chọn màn hình mà khung ngoài đè lên nhiều nhất. Cửa sổ không còn chạm màn
// hình nào (màn hình đã rút, vị trí cũ ngoài desktop) được căn giữa trên vùng dự
// phòng. Kích thước client bị kẹp vào vùng làm việc, khung ngoài được kéo trọn
// vào trong; cửa sổ đã nằm trọn bên trong thì giữ nguyên.
inline std::optional<Placement> PlaceWindow(const std::vector<WorkArea>& areas,
                                            const PlacementRequest& request) {
  const auto scale_for = [&](std::size_t index) {
    const float scale = request.scale.value_or(areas[index].scale);
    return scale > 0 && std::isfinite(scale) ? scale : 1.0f;
  };
  std::optional<std::size_t> chosen;
  if (request.position && std::isfinite(request.position->x) &&
      std::isfinite(request.position->y)) {
    float best = 0;
    for (std::size_t i = 0; i < areas.size(); ++i) {
      if (!ValidArea(areas[i])) continue;
      const float scale = scale_for(i);
      const Rect outer{request.position->x * scale,
                       request.position->y * scale,
                       (request.client.width + request.frame.width) * scale,
                       (request.client.height + request.frame.height) * scale};
      const float overlap = OverlapArea(outer, areas[i].bounds);
      if (overlap > best) {
        best = overlap;
        chosen = i;
      }
    }
  }
  const bool keep_anchor = chosen.has_value();
  if (!chosen && request.fallback_area &&
      *request.fallback_area < areas.size() &&
      ValidArea(areas[*request.fallback_area]))
    chosen = request.fallback_area;
  for (std::size_t i = 0; !chosen && i < areas.size(); ++i)
    if (areas[i].primary && ValidArea(areas[i])) chosen = i;
  for (std::size_t i = 0; !chosen && i < areas.size(); ++i)
    if (ValidArea(areas[i])) chosen = i;
  if (!chosen) return std::nullopt;

  const Rect& bounds = areas[*chosen].bounds;
  const float scale = scale_for(*chosen);
  // Sai số float khi đổi logic sang desktop; nhỏ hơn nhiều so với một pixel.
  constexpr float kEpsilon = 0.01f;
  Placement placement;
  placement.area = *chosen;
  placement.scale = scale;
  placement.client = request.client;
  // Chỗ trống cho client trong vùng làm việc, đơn vị desktop.
  const float available_width =
      std::max(0.0f, bounds.width - request.frame.width * scale);
  const float available_height =
      std::max(0.0f, bounds.height - request.frame.height * scale);
  const auto fit = [&](float requested, float minimum, float available) {
    if (requested * scale <= available + kEpsilon) return requested;
    placement.clamped = true;
    return std::max(minimum, available / scale);
  };
  placement.client.width = fit(request.client.width,
                               std::min(request.min_client.width,
                                        request.client.width),
                               available_width);
  placement.client.height = fit(request.client.height,
                                std::min(request.min_client.height,
                                         request.client.height),
                                available_height);
  const float outer_width = std::ceil(
      (placement.client.width + request.frame.width) * scale - kEpsilon);
  const float outer_height = std::ceil(
      (placement.client.height + request.frame.height) * scale - kEpsilon);
  const float min_x = std::ceil(bounds.x);
  const float min_y = std::ceil(bounds.y);
  const float max_x =
      std::max(min_x, std::floor(bounds.x + bounds.width - outer_width));
  const float max_y =
      std::max(min_y, std::floor(bounds.y + bounds.height - outer_height));
  if (keep_anchor) {
    placement.position = {
        std::clamp(std::round(request.position->x * scale), min_x, max_x),
        std::clamp(std::round(request.position->y * scale), min_y, max_y)};
  } else {
    placement.position = {
        std::clamp(std::round(bounds.x + (bounds.width - outer_width) / 2),
                   min_x, max_x),
        std::clamp(std::round(bounds.y + (bounds.height - outer_height) / 2),
                   min_y, max_y)};
  }
  return placement;
}

}  // namespace crossdesk::window_geometry

#endif