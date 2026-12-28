#ifndef _WINDOW_WORK_AREA_H_
#define _WINDOW_WORK_AREA_H_

// Do fork sở hữu: vùng làm việc (trừ menu bar, taskbar, dock) của mọi màn hình
// theo SDL, dùng chung cho mọi cửa sổ của ứng dụng để không cửa sổ nào lớn hơn
// màn hình nó mở trên đó hoặc nằm ngoài màn hình. Phép tính thuần ở
// window_geometry::PlaceWindow; tệp này chỉ đọc SDL và áp kết quả lên Slint.

#include <SDL3/SDL.h>
#include <slint.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "application/window_geometry.h"

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include "platform/window_drag.h"
#endif

namespace crossdesk::window_work_area {

// Số đơn vị desktop của SDL trên một đơn vị logic của Slint, xem
// window_geometry::DesktopScale.
inline float DesktopScale(SDL_DisplayID display, float logical_scale) {
#if defined(__APPLE__)
  constexpr bool kDesktopInPoints = true;
#else
  constexpr bool kDesktopInPoints = false;
#endif
  const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display);
  return window_geometry::DesktopScale(kDesktopInPoints, logical_scale,
                                       mode ? mode->pixel_density : 1.0f);
}

// Tỷ lệ desktop của một vị trí đã lưu, từ scale của cửa sổ lúc lưu
// (gallery::WindowState::PositionScale; 0 khi không rõ, tệp do bản cũ ghi).
// macOS lưu vị trí theo point nên tỷ lệ luôn là 1.
inline std::optional<float> SavedPositionScale([[maybe_unused]] float saved_scale) {
#if defined(__APPLE__)
  return 1.0f;
#else
  if (!(saved_scale > 0.0f) || !std::isfinite(saved_scale)) return std::nullopt;
  return DesktopScale(SDL_GetPrimaryDisplay(), saved_scale);
#endif
}

struct Desktop {
  std::vector<SDL_DisplayID> displays;
  std::vector<window_geometry::WorkArea> areas;

  std::optional<std::size_t> Find(SDL_DisplayID display) const {
    for (std::size_t i = 0; i < displays.size(); ++i)
      if (displays[i] == display) return i;
    return std::nullopt;
  }
};

inline Desktop QueryDesktop() {
  Desktop desktop;
  int count = 0;
  SDL_DisplayID* displays = SDL_GetDisplays(&count);
  const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
  for (int i = 0; displays && i < count; ++i) {
    SDL_Rect bounds{};
    if (!SDL_GetDisplayUsableBounds(displays[i], &bounds) || bounds.w <= 0 ||
        bounds.h <= 0)
      continue;
    desktop.displays.push_back(displays[i]);
    desktop.areas.push_back(
        {{float(bounds.x), float(bounds.y), float(bounds.w), float(bounds.h)},
         DesktopScale(displays[i], SDL_GetDisplayContentScale(displays[i])),
         displays[i] == primary});
  }
  SDL_free(displays);
  return desktop;
}

// Wayland không cho ứng dụng đặt vị trí cửa sổ, compositor quyết định.
inline bool CanPosition([[maybe_unused]] const slint::Window& window) {
#if defined(__linux__) && !defined(__OHOS__)
  if (window.wayland_surface()) return false;
  const char* driver = SDL_GetCurrentVideoDriver();
  return driver && SDL_strcmp(driver, "wayland") != 0;
#else
  return true;
#endif
}

// Kích thước client hiện tại, đơn vị logic.
inline window_geometry::Size CurrentSize(const slint::Window& window) {
  const auto size = window.size();
  const float scale = std::max(1.0f, window.scale_factor());
  return {size.width / scale, size.height / scale};
}

// Màn hình chứa tâm cửa sổ (kể cả cửa sổ chưa hiện, theo vị trí đã đặt).
inline SDL_DisplayID DisplayOf(const slint::Window& window) {
  const auto position = window.position();
  const auto size = window.size();
#if defined(__APPLE__)
  const float scale = std::max(window.scale_factor(), 0.01f);
  const SDL_Point center{
      static_cast<int>(
          std::lround(position.x / scale + size.width / (2.0f * scale))),
      static_cast<int>(
          std::lround(position.y / scale + size.height / (2.0f * scale)))};
#else
  const SDL_Point center{position.x + static_cast<int>(size.width / 2),
                         position.y + static_cast<int>(size.height / 2)};
#endif
  const SDL_DisplayID display = SDL_GetDisplayForPoint(&center);
  return display != 0 ? display : SDL_GetPrimaryDisplay();
}

// Tỷ lệ desktop của một cửa sổ đã có cửa sổ gốc, theo scale thật của nó.
inline float WindowDesktopScale(const slint::Window& window) {
  return DesktopScale(DisplayOf(window), window.scale_factor());
}

// Phần khung gốc cộng vào vùng client (trái+phải, trên+dưới), đơn vị logic.
// Thanh tiêu đề tự vẽ (Linux X11) nằm sẵn trong vùng client.
inline window_geometry::Size NativeFrame([[maybe_unused]] bool custom_titlebar) {
#if defined(__APPLE__)
  return {0.0f, MainWindowInitialPositionYOffset()};
#elif defined(_WIN32)
  // Khung chuẩn của winit ở 96 DPI. Khung ở DPI cao hơn nhỏ hơn một chút theo
  // đơn vị logic nên ước lượng này luôn đủ chỗ.
  RECT frame{};
  if (AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE,
                               WS_EX_WINDOWEDGE, USER_DEFAULT_SCREEN_DPI))
    return {float(frame.right - frame.left), float(frame.bottom - frame.top)};
  return {16.0f, 39.0f};
#else
  if (custom_titlebar) return {};
  return {16.0f, 40.0f};
#endif
}

// Vùng client lớn nhất một cửa sổ có thể có trên vùng làm việc, đơn vị logic.
inline window_geometry::Size ClientArea(const window_geometry::WorkArea& area,
                                        window_geometry::Size frame,
                                        std::optional<float> scale = {}) {
  const float desktop_scale = scale.value_or(area.scale);
  return {std::max(0.0f, area.bounds.width / desktop_scale - frame.width),
          std::max(0.0f, area.bounds.height / desktop_scale - frame.height)};
}

// Đặt vị trí khung ngoài theo toạ độ desktop của SDL: point trên macOS, pixel
// vật lý trên Windows và Linux (Wayland bỏ qua vị trí, compositor tự đặt).
inline void SetDesktopPosition(slint::Window& window,
                               window_geometry::Point position) {
#if defined(__APPLE__)
  // Trước khi winit tạo NSWindow, vị trí ban đầu là gốc vùng content chứ không
  // phải khung ngoài (xem MainWindowInitialPositionYOffset).
  const float initial_y =
      window.appkit_view() ? 0.0f : MainWindowInitialPositionYOffset();
  window.set_position(
      slint::LogicalPosition({position.x, position.y + initial_y}));
#else
  window.set_position(slint::PhysicalPosition(
      {int32_t(std::lround(position.x)), int32_t(std::lround(position.y))}));
#endif
}

}  // namespace crossdesk::window_work_area

#endif
