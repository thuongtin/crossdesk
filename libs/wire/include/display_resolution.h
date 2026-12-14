/*
 * @Author: DI JUNKUN
 * @Date: 2026-11-11
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _DISPLAY_RESOLUTION_H_
#define _DISPLAY_RESOLUTION_H_

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace crossdesk {

inline constexpr int kMaxResolutionDisplays = 32;
inline constexpr int kMaxDisplayResolutionModes = 256;

struct DisplayResolution {
  int width = 0;
  int height = 0;
  bool operator==(const DisplayResolution &other) const {
    return width == other.width && height == other.height;
  }
};

inline bool ValidDisplayResolution(const DisplayResolution &mode) {
  return mode.width > 0 && mode.height > 0 && mode.width <= 32768 &&
         mode.height <= 32768;
}

// Persist the native identity, never the display's position in a session.
struct DisplayResolutionPreference {
  std::string display_key;
  DisplayResolution resolution;
  std::optional<DisplayResolution> pixel_size;
};

struct DisplayResolutionInfo {
  int display_id = 0;
  // Opaque native identity: reject requests for a replaced/hot-unplugged
  // screen.
  std::string display_key;
  DisplayResolution current;
  std::vector<DisplayResolution> modes;
  std::optional<DisplayResolution> pixel_size;
  // Màn hình ảo do chính host tạo: dựng được cả chế độ không có trong modes, tới chừng này pixel vật lý.
  // Host không có khả năng này, và mọi host bản cũ, để trống.
  std::optional<DisplayResolution> custom_limit;
  // Known to the host only: never sent and not part of the comparison below.
  // 0 when unknown.
  double refresh_rate = 0;
  DisplayResolutionPreference CurrentPreference() const {
    return {display_key, current, pixel_size};
  }
  bool operator==(const DisplayResolutionInfo &other) const {
    return display_id == other.display_id && display_key == other.display_key &&
           current == other.current && modes == other.modes && pixel_size == other.pixel_size &&
           custom_limit == other.custom_limit;
  }
};

// Why a controller asks for a mode. Hosts that do not know the field apply the
// mode like a picked one; hosts that do know it echo it in their reply.
enum class DisplayResolutionReason {
  kPicked,     // chosen in the resolution menu
  kFitWindow,  // follows the size of the session window ("Match my screen")
  kRelease,    // the window no longer needs the display; resolution is the mode from before
};

struct DisplayResolutionChange {
  int display_id = 0;
  std::string display_key;
  DisplayResolution resolution;
  uint32_t request_id = 0;
  bool accepted = false;
  DisplayResolutionReason reason = DisplayResolutionReason::kPicked;
  // Chỉ gửi cho màn hình có custom_limit, nên yêu cầu tới host bản cũ không đổi một byte nào.
  std::optional<DisplayResolution> pixel_size;
};

// JSON-free boundary for native bridges that do not expose the JSON library.
bool ParseDisplayResolutionPreferences(
    const std::string &text, std::vector<DisplayResolutionPreference> &result);

inline bool ValidDisplayResolutionPreference(
    const DisplayResolutionPreference &preference) {
  return !preference.display_key.empty() &&
         preference.display_key.size() <= 1024 &&
         preference.display_key.find('\0') == std::string::npos &&
         ValidDisplayResolution(preference.resolution) &&
         (!preference.pixel_size || ValidDisplayResolution(*preference.pixel_size));
}

// Desktop nhỏ hơn mức này thì hộp thoại của hệ điều hành không đủ chỗ.
inline constexpr int kMinDesktopLongSide = 1024;
inline constexpr int kMinDesktopShortSide = 600;

// Số pixel mà màn hình ảo dựng được cho một kích thước: mật độ đúng 1x hoặc 2x, không quá giới hạn của nó.
inline bool SupportsCustomPixels(const DisplayResolutionInfo &display,
                                 const DisplayResolution &size,
                                 const DisplayResolution &pixels) {
  if (!display.custom_limit || !ValidDisplayResolution(size) || !ValidDisplayResolution(pixels))
    return false;
  const int density = pixels.width / size.width;
  return (density == 1 || density == 2) &&
         pixels == DisplayResolution{size.width * density, size.height * density} &&
         pixels.width <= display.custom_limit->width && pixels.height <= display.custom_limit->height;
}

// Chế độ ngoài danh sách mà host dựng được.
inline bool SupportsCustomResolution(const DisplayResolutionInfo &display,
                                     const DisplayResolution &size,
                                     const DisplayResolution &pixels) {
  return SupportsCustomPixels(display, size, pixels) &&
         std::max(size.width, size.height) >= kMinDesktopLongSide &&
         std::min(size.width, size.height) >= kMinDesktopShortSide;
}

inline bool SupportsDisplayResolution(const DisplayResolutionInfo &display,
                                      const DisplayResolutionChange &change) {
  if (display.display_id != change.display_id || display.display_key != change.display_key)
    return false;
  const bool listed = std::find(display.modes.begin(), display.modes.end(),
                                change.resolution) != display.modes.end();
  if (!display.custom_limit || !change.pixel_size)
    return listed;
  // Số pixel đi thẳng vào danh sách chế độ của màn hình ảo, kể cả khi kích thước có trong danh sách.
  return listed ? SupportsCustomPixels(display, change.resolution, *change.pixel_size)
                : SupportsCustomResolution(display, change.resolution, *change.pixel_size);
}

} // namespace crossdesk

#endif
