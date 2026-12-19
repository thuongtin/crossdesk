/*
 * @Author: DI JUNKUN
 * @Date: 2026-11-11
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _DISPLAY_RESOLUTION_WIN_H_
#define _DISPLAY_RESOLUTION_WIN_H_

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "display_info.h"
#include "display_label.h"
#include "display_placement.h"
#include "display_mode_record.h"
#include "late_display_modes.h"
#include "rd_log.h"
#include <display_resolution.h>

namespace crossdesk {

// Injectable Win32 calls keep mode selection and failure handling testable
// without changing the developer's desktop.
struct WindowsResolutionApi {
  decltype(&EnumDisplaySettingsW) enumerate = &EnumDisplaySettingsW;
  decltype(&ChangeDisplaySettingsExW) change = &ChangeDisplaySettingsExW;
};

inline DisplayModeRecord::Mode WindowsModeSignature(const DEVMODEW &mode) {
  return {mode.dmPelsWidth, mode.dmPelsHeight, mode.dmBitsPerPel,
          mode.dmDisplayFrequency, mode.dmDisplayFlags,
          mode.dmDisplayOrientation, mode.dmDisplayFixedOutput};
}

inline void KeepWindowsDisplayLayout(DEVMODEW &mode, const DEVMODEW &current) {
  mode.dmPosition = current.dmPosition;
  mode.dmDisplayOrientation = current.dmDisplayOrientation;
  mode.dmDisplayFixedOutput = current.dmDisplayFixedOutput;
  mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL |
                  DM_DISPLAYFLAGS | DM_DISPLAYFREQUENCY |
                  (current.dmFields & (DM_POSITION | DM_DISPLAYORIENTATION |
                                       DM_DISPLAYFIXEDOUTPUT));
}

inline std::vector<DEVMODEW>
WindowsResolutionModes(const wchar_t *device, const DEVMODEW &current,
                       const WindowsResolutionApi &api = {}) {
  std::map<std::pair<int, int>, DEVMODEW> modes;
  for (DWORD index = 0; index < 16384; ++index) {
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!api.enumerate(device, index, &mode))
      break;
    if (mode.dmBitsPerPel != current.dmBitsPerPel ||
        (mode.dmDisplayFlags & DM_INTERLACED) || mode.dmPelsWidth > 32768 ||
        mode.dmPelsHeight > 32768 ||
        !ValidDisplayResolution(
            {int(mode.dmPelsWidth), int(mode.dmPelsHeight)}))
      continue;
    // Keep orientation, placement and scaling while choosing the nearest
    // supported refresh rate to the existing desktop mode.
    KeepWindowsDisplayLayout(mode, current);
    const auto key =
        std::make_pair(int(mode.dmPelsWidth), int(mode.dmPelsHeight));
    const auto found = modes.find(key);
    if (found == modes.end() ||
        std::abs(double(mode.dmDisplayFrequency) - current.dmDisplayFrequency) <
            std::abs(double(found->second.dmDisplayFrequency) -
                     current.dmDisplayFrequency))
      modes[key] = mode;
  }
  std::vector<DEVMODEW> result;
  for (auto it = modes.rbegin(); it != modes.rend(); ++it) {
    result.push_back(it->second);
    if (result.size() == kMaxDisplayResolutionModes)
      break;
  }
  return result;
}

// unseen: Windows đã nhận lệnh mà màn hình chưa ở chế độ đó, nên nó vẫn có thể đổi sau khi hàm này trả về.
// in_flight: một lệnh trước còn có thể tới, nên màn hình đang báo đúng chế độ này thì cũng phải đặt lại.
inline bool ApplyWindowsResolutionMode(const wchar_t *device,
                                       DisplayResolution requested,
                                       const WindowsResolutionApi &api = {},
                                       const BeforeDisplayModeChange &before = {},
                                       bool defer_verification = false,
                                       bool *unseen = nullptr,
                                       bool in_flight = false) {
  const auto label = GetDisplayLabel(device);
  if (!ValidDisplayResolution(requested))
    return false;
  DEVMODEW current{};
  current.dmSize = sizeof(current);
  if (!api.enumerate(device, ENUM_CURRENT_SETTINGS, &current)) {
    LOG_WARN("Display resolution: {} cannot read current mode", label);
    return false;
  }
  for (auto mode : WindowsResolutionModes(device, current, api)) {
    if (mode.dmPelsWidth != requested.width ||
        mode.dmPelsHeight != requested.height)
      continue;
    const bool shown = current.dmPelsWidth == requested.width &&
                       current.dmPelsHeight == requested.height;
    if (shown && !in_flight) return true;
    const LONG test = api.change(device, &mode, nullptr, CDS_TEST, nullptr);
    LOG_INFO("Display resolution: {} {}x{}@{} -> {}x{}@{}, CDS_TEST={}", label,
             current.dmPelsWidth, current.dmPelsHeight, current.dmDisplayFrequency,
             mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency, test);
    if (test != DISP_CHANGE_SUCCESSFUL)
      return false;
    if (before) {
      if (!before({WindowsModeSignature(current), WindowsModeSignature(mode)})) {
        LOG_WARN("Display resolution: {} recovery preparation or identity check failed", label);
        return false;
      }
      DEVMODEW latest{};
      latest.dmSize = sizeof(latest);
      if (!api.enumerate(device, ENUM_CURRENT_SETTINGS, &latest) ||
          WindowsModeSignature(latest) != WindowsModeSignature(current)) {
        LOG_WARN("Display resolution: {} mode unavailable or changed before apply", label);
        return false;
      }
      KeepWindowsDisplayLayout(mode, latest);
    }
    // Dynamic change only; never persist remote choices in the user's registry.
    const LONG result = api.change(device, &mode, nullptr, shown ? CDS_RESET : 0, nullptr);
    LOG_INFO("Display resolution: {} ChangeDisplaySettingsExW result={}", label, result);
    if (result != DISP_CHANGE_SUCCESSFUL) return false;
    if (unseen) *unseen = true;
    // Live requests verify against the actual snapshot used for the reply.
    // Startup preferences still use the synchronous path and its own retry loop.
    if (defer_verification) return true;
    DEVMODEW applied{};
    applied.dmSize = sizeof(applied);
    if (api.enumerate(device, ENUM_CURRENT_SETTINGS, &applied) &&
        applied.dmPelsWidth == requested.width &&
        applied.dmPelsHeight == requested.height) {
      if (unseen) *unseen = false;
      return true;
    }
    const LONG rollback = api.change(device, &current, nullptr, 0, nullptr);
    LOG_WARN("Display resolution: {} verification failed, read {}x{}@{}, rollback={}",
             label, applied.dmPelsWidth, applied.dmPelsHeight, applied.dmDisplayFrequency, rollback);
    return false;
  }
  LOG_WARN("Display resolution: {} mode {}x{} no longer available", label,
           requested.width, requested.height);
  return false;
}

// Trả về chế độ mà một tiến trình đã chết để lại chưa trả. Nó chỉ đổi chế độ tạm thời, nên registry vẫn giữ
// chế độ gốc đủ cả tần số quét và vị trí: gọi với mode null là quay về đúng chế độ đó. Chế độ gốc vốn cũng
// là chế độ tạm thời (registry ghi cỡ khác) thì chọn lại theo kích thước.
inline bool RecoverWindowsResolutionMode(const wchar_t *device,
                                         DisplayResolution original,
                                         const WindowsResolutionApi &api = {}) {
  const auto is_original = [&](DWORD which) {
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    return api.enumerate(device, which, &mode) &&
           int(mode.dmPelsWidth) == original.width &&
           int(mode.dmPelsHeight) == original.height;
  };
  if (is_original(ENUM_REGISTRY_SETTINGS) &&
      api.change(device, nullptr, nullptr, 0, nullptr) == DISP_CHANGE_SUCCESSFUL &&
      is_original(ENUM_CURRENT_SETTINGS))
    return true;
  return ApplyWindowsResolutionMode(device, original, api);
}

inline bool WindowsResolutionDeviceKey(const std::wstring &device,
                                       std::string &key) {
  DISPLAY_DEVICEW target{};
  target.cb = sizeof(target);
  if (!EnumDisplayDevicesW(device.c_str(), 0, &target,
                           EDD_GET_DEVICE_INTERFACE_NAME) ||
      !target.DeviceID[0])
    return false;
  key = WideToUtf8(device) + "|" + WideToUtf8(target.DeviceID);
  return true;
}

inline bool ResolveWindowsResolutionDisplay(const DisplayInfo &display,
                                            std::wstring &device,
                                            std::string &key) {
  if (display.width <= 0 || display.height <= 0)
    return false;
  MONITORINFOEXW monitor{};
  monitor.cbSize = sizeof(monitor);
  if (display.handle &&
      GetMonitorInfoW(static_cast<HMONITOR>(display.handle), &monitor) &&
      GetDisplayLabel(monitor.szDevice) == display.name) {
    device = monitor.szDevice;
  } else {
    // Windows can invalidate or recycle HMONITOR before capture updates.
    // Resolve by name and still check the interface key before any change.
    for (DWORD index = 0; index < 256; ++index) {
      DISPLAY_DEVICEW adapter{};
      adapter.cb = sizeof(adapter);
      if (!EnumDisplayDevicesW(nullptr, index, &adapter, 0))
        break;
      if ((adapter.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) &&
          GetDisplayLabel(adapter.DeviceName) == display.name) {
        device = adapter.DeviceName;
        break;
      }
    }
    if (device.empty())
      return false;
  }
  return WindowsResolutionDeviceKey(device, key);
}

inline bool SameWindowsResolutionMode(const DEVMODEW &mode,
                                      const DEVMODEW &original) {
  return mode.dmPelsWidth == original.dmPelsWidth &&
         mode.dmPelsHeight == original.dmPelsHeight &&
         mode.dmBitsPerPel == original.dmBitsPerPel &&
         mode.dmDisplayFrequency == original.dmDisplayFrequency &&
         mode.dmDisplayFlags == original.dmDisplayFlags &&
         (!(original.dmFields & DM_DISPLAYORIENTATION) ||
          mode.dmDisplayOrientation == original.dmDisplayOrientation) &&
         (!(original.dmFields & DM_DISPLAYFIXEDOUTPUT) ||
          mode.dmDisplayFixedOutput == original.dmDisplayFixedOutput);
}

// Chỗ của các màn hình mà ứng dụng đang đổi chế độ. Chỉ dùng khi đang giữ khoá đổi chế độ của host.
inline DisplayPlacements &WindowsDisplayPlacements() {
  static DisplayPlacements placements;
  return placements;
}

// Những lần đổi đã gửi mà chưa thấy có hiệu lực. Cũng chỉ dùng khi đang giữ khoá đổi chế độ của host.
inline LateDisplayModes &WindowsLateModes() {
  static LateDisplayModes late;
  return late;
}

inline DisplayPlacements::Locate
LocateWindowsDisplay(const WindowsResolutionApi &api = {}) {
  return [api](const std::wstring &device) -> std::optional<DisplayPosition> {
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!api.enumerate(device.c_str(), ENUM_CURRENT_SETTINGS, &mode))
      return std::nullopt;
    return DisplayPosition{mode.dmPosition.x, mode.dmPosition.y};
  };
}

// Trả về true khi màn hình chắc chắn đã về chế độ gốc, kể cả khi còn một lần đổi chưa thấy có hiệu lực.
// chosen: chỗ mà người ngồi ở host đã tự xếp màn hình này vào, thay cho vị trí gốc.
inline bool RestoreWindowsResolutionMode(
    const wchar_t *device, const std::string &key, const DEVMODEW &original,
    std::optional<DisplayPosition> chosen, LateDisplayModes &late,
    const WindowsResolutionApi &api = {},
    LateDisplayModes::Clock::time_point now = LateDisplayModes::Clock::now()) {
  DEVMODEW current{};
  current.dmSize = sizeof(current);
  if (!api.enumerate(device, ENUM_CURRENT_SETTINGS, &current)) return false;
  const auto at_original = [&] {
    return api.enumerate(device, ENUM_CURRENT_SETTINGS, &current) &&
           SameWindowsResolutionMode(current, original);
  };
  const auto send = [&](bool reset) {
    auto mode = original;
    if (chosen) mode.dmPosition = {chosen->x, chosen->y};
    const LONG test = api.change(device, &mode, nullptr, CDS_TEST, nullptr);
    if (test != DISP_CHANGE_SUCCESSFUL) {
      LOG_WARN("Display resolution: {} restore {}x{}@{} CDS_TEST={}", GetDisplayLabel(device),
               mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency, test);
      return false;
    }
    // Windows bỏ qua lệnh về đúng chế độ nó đang báo, trừ khi có CDS_RESET.
    const LONG result = api.change(device, &mode, nullptr, reset ? CDS_RESET : 0, nullptr);
    LOG_INFO("Display resolution: {} restore {}x{}@{} reset={} result={}", GetDisplayLabel(device),
             mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency, reset, result);
    return result == DISP_CHANGE_SUCCESSFUL;
  };
  if (late.Restore(key, WindowsModeSignature(original), now, at_original, send)) return true;
  if (late.Awaits(key))
    LOG_INFO("Display resolution: {} restore not settled yet, read {}x{}@{}",
             GetDisplayLabel(device), current.dmPelsWidth, current.dmPelsHeight,
             current.dmDisplayFrequency);
  return false;
}

inline std::function<bool()> CaptureWindowsDisplayResolution(
    const std::vector<DisplayInfo> &displays,
    const DisplayResolutionChange &change,
    const WindowsResolutionApi &api = {}) {
  if (change.display_id < 0 || change.display_id >= int(displays.size()))
    return {};
  std::wstring device;
  std::string key;
  if (!ResolveWindowsResolutionDisplay(displays[change.display_id], device, key) ||
      key != change.display_key)
    return {};
  DEVMODEW original{};
  original.dmSize = sizeof(original);
  if (!api.enumerate(device.c_str(), ENUM_CURRENT_SETTINGS, &original)) return {};
  // Gọi lại giữa phiên là để quay lui về chế độ ngay trước đó, nên chỉ lần đầu mới giữ và thả vị trí.
  const bool baseline = WindowsDisplayPlacements().Hold(device, {original.dmPosition.x, original.dmPosition.y});
  return [device, key, original, api, baseline] {
    std::string current_key;
    // Resolve the native output, not a capture slot or stale HMONITOR. Never
    // apply a saved mode to a different monitor plugged into the same output.
    if (!WindowsResolutionDeviceKey(device, current_key) || current_key != key)
      return false;
    auto &placements = WindowsDisplayPlacements();
    const bool restored = placements.Around(LocateWindowsDisplay(api), [&] {
      return RestoreWindowsResolutionMode(device.c_str(), key, original,
                                          placements.ChosenByOwner(device),
                                          WindowsLateModes(), api);
    }, [] { return WindowsLateModes().Any(); });
    if (restored && baseline) placements.Release(device);
    return restored;
  };
}

inline std::vector<DisplayResolutionInfo>
QueryWindowsDisplayResolutions(const std::vector<DisplayInfo> &displays) {
  std::vector<DisplayResolutionInfo> result;
  for (int index = 0;
       index < int(displays.size()) && index < kMaxResolutionDisplays;
       ++index) {
    DisplayResolutionInfo info;
    info.display_id = index;
    std::wstring device;
    if (!ResolveWindowsResolutionDisplay(displays[index], device,
                                         info.display_key))
      continue;
    DEVMODEW current{};
    current.dmSize = sizeof(current);
    if (!EnumDisplaySettingsW(device.c_str(), ENUM_CURRENT_SETTINGS, &current))
      continue;
    info.current = {int(current.dmPelsWidth), int(current.dmPelsHeight)};
    if (!ValidDisplayResolution(info.current))
      continue;
    info.refresh_rate = current.dmDisplayFrequency;
    for (const auto &mode : WindowsResolutionModes(device.c_str(), current))
      info.modes.push_back({int(mode.dmPelsWidth), int(mode.dmPelsHeight)});
    result.push_back(std::move(info));
  }
  return result;
}

// recover: trả chế độ gốc do một tiến trình đã chết để lại, thay vì đổi theo yêu cầu của viewer.
inline bool
ApplyWindowsDisplayResolution(const std::vector<DisplayInfo> &displays,
                              const DisplayResolutionChange &change,
                              bool recover = false,
                              bool defer_verification = false) {
  if (change.display_id < 0 || change.display_id >= int(displays.size()))
    return false;
  std::wstring device;
  std::string key;
  if (!ResolveWindowsResolutionDisplay(displays[change.display_id], device,
                                       key) ||
      key != change.display_key) {
    LOG_WARN("Display resolution: request={} slot={} target unavailable or replaced",
             change.request_id, change.display_id);
    return false;
  }
  auto &late = WindowsLateModes();
  return WindowsDisplayPlacements().Around(LocateWindowsDisplay(), [&] {
    if (recover) return RecoverWindowsResolutionMode(device.c_str(), change.resolution);
    const bool in_flight = late.Awaits(change.display_key);
    bool unseen = false;
    const bool applied = ApplyWindowsResolutionMode(
        device.c_str(), change.resolution, {},
        [&](const DisplayModeRecord &) {
          return WindowsResolutionDeviceKey(device, key) && key == change.display_key;
        },
        defer_verification, &unseen, in_flight);
    if (unseen || (applied && in_flight))
      late.Sent(change.display_key, change.resolution, LateDisplayModes::Clock::now());
    return applied;
  }, [&] { return late.Any(); });
}

} // namespace crossdesk

#endif
