#ifndef CROSSDESK_HEADLESS_DISPLAY_RESOLUTION_H_
#define CROSSDESK_HEADLESS_DISPLAY_RESOLUTION_H_

#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "../screen_capturer/display_resolution_mac.h"
#include "headless_display.h"

// Đọc và đổi chế độ màn hình của host macOS. Màn hình thật chỉ có các chế độ hệ điều hành liệt kê; màn hình headless
// do chính CrossDesk tạo thì dựng được cả chế độ không có trong danh sách của nó.
namespace crossdesk {

inline bool ShowOnHeadlessDisplay(const std::vector<DisplayInfo>& displays, const DisplayResolutionChange& change,
                                  const std::optional<DisplayResolution>& pixel_size) {
  return pixel_size && MacHeadlessDisplay::Show(MacDisplayOf(displays, change), {change.resolution, *pixel_size});
}

inline std::vector<DisplayResolutionInfo> QueryMacHostResolutions(const std::vector<DisplayInfo>& displays) {
  auto available = QueryMacDisplayResolutions(displays);
  for (auto& info : available)
    info.custom_limit =
        MacHeadlessDisplay::CustomLimit(MacDisplayOf(displays, {info.display_id, info.display_key}));
  return available;
}

// Chế độ gốc có thể không còn trong danh sách khi phải trả về, nên màn hình headless được dựng lại chế độ đó. Chỉ bản
// thân nó mới biết khi nào là xong thật, nên restore của hệ điều hành chỉ trả nốt tần số quét.
inline std::function<bool()> CaptureMacHostResolution(const std::vector<DisplayInfo>& displays,
                                                      const DisplayResolutionChange& change) {
  auto restore = CaptureMacDisplayResolution(displays, change);
  const CGDirectDisplayID id = MacDisplayOf(displays, change);
  if (!restore || !MacHeadlessDisplay::Owns(id)) return restore;
  const MacResolutionModes modes(id);
  const auto pixels = MacDisplayPixelSize(modes.current);
  if (!pixels) return {};
  return [id, original = virtual_display::Mode{MacDisplayResolution(modes.current), *pixels},
          restore = std::move(restore)] {
    if (!MacHeadlessDisplay::Restore(id, original)) return false;
    restore();
    return true;
  };
}

inline bool ApplyMacHostResolution(const std::vector<DisplayInfo>& displays, const DisplayResolutionChange& change,
                                   const std::optional<DisplayResolution>& pixel_size) {
  return ApplyMacDisplayResolution(displays, change, pixel_size) ||
         ShowOnHeadlessDisplay(displays, change, pixel_size);
}

}  // namespace crossdesk

#endif  // CROSSDESK_HEADLESS_DISPLAY_RESOLUTION_H_
