/*
 * @Author: DI JUNKUN
 * @Date: 2026-12-03
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _WINDOWS_KEYBOARD_INPUT_H_
#define _WINDOWS_KEYBOARD_INPUT_H_

#include <Windows.h>

#include <cstdint>

#include "windows_input_marker.h"
#include "windows_key_metadata.h"

namespace crossdesk {

inline bool PreferSideSpecificVkInjection(int key_code) {
  switch (key_code) {
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
      return true;
    default:
      return false;
  }
}

// Các phím bàn phím số mà Num Lock của host đổi thành Home, End, mũi tên... khi chỉ nhận scan code.
inline bool IsKeypadKeyChangedByNumLock(int key_code) {
  return (key_code >= VK_NUMPAD0 && key_code <= VK_NUMPAD9) || key_code == VK_DECIMAL || key_code == VK_CLEAR;
}

inline INPUT BuildWindowsKeyboardInput(int key_code, bool is_down,
                                       uint32_t scan_code, bool extended) {
  INPUT input{};
  input.type = INPUT_KEYBOARD;
  input.ki.wVk = static_cast<WORD>(key_code);
  input.ki.dwFlags = is_down ? 0 : KEYEVENTF_KEYUP;
  input.ki.dwExtraInfo = static_cast<ULONG_PTR>(kInjectedKeyboardInputMarker);

  if (key_code == VK_PACKET) {
    // The controller hook's scanCode carries a UTF-16 code unit for VK_PACKET.
    // Preserve it before the physical scan-code path strips the high byte.
    input.ki.wVk = 0;
    input.ki.wScan = static_cast<WORD>(scan_code);
    input.ki.dwFlags |= KEYEVENTF_UNICODE;
    return input;
  }

  if (key_code == VK_PAUSE) {
    // Pause uses E1 1D 45. SendInput's extended flag can only encode E0,
    // and scan-only 45 means Num Lock. Keep the VK and the message scan code.
    input.ki.wScan = 0x45;
    return input;
  }

  if (key_code == VK_NUMLOCK) {
    // The hook reports physical Num Lock as E0 45, but SendInput does not
    // interpret that scan-only event as VK_NUMLOCK. Send the logical lock key
    // with its scan metadata so Windows toggles the destination's own state.
    input.ki.wScan = 0x45;
    input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    return input;
  }

  if (key_code == VK_PAUSE) {
    // Pause dùng chung scan code 45 với Num Lock, còn MapVirtualKey trả về E1 1D mà SendInput đọc thành Ctrl phải.
    input.ki.wScan = 0x45;
    return input;
  }

  // Viewer không gửi scan code (Mac, điện thoại) chỉ nói người dùng muốn gõ gì: chữ số phải ra chữ số dù host đang
  // tắt Num Lock, gồm cả màn hình đăng nhập. Viewer gửi scan code thật thì phím Num Lock của nó đổi trạng thái của
  // host, nên host vẫn phải tự chọn nghĩa như với bàn phím cắm trực tiếp.
  const bool keep_keypad_meaning = scan_code == 0 && IsKeypadKeyChangedByNumLock(key_code);
  if (scan_code == 0) {
    // A controller without Num Lock sends logical keypad digits. Resolving
    // them to scans would turn them into navigation when Num Lock is off.
    if ((key_code >= VK_NUMPAD0 && key_code <= VK_NUMPAD9) ||
        key_code == VK_DECIMAL) return input;

    // Some layouts omit E0 for navigation in MapVirtualKey. Keep explicit
    // scan metadata, including non-extended keypad navigation.
    LookupWindowsKeyMetadataFromVk(key_code, &scan_code, &extended);
  }
  const UINT resolved_scan_code =
      scan_code != 0
          ? static_cast<UINT>(scan_code & 0xFF) | (extended ? 0xE000u : 0u)
          : MapVirtualKeyW(static_cast<UINT>(key_code), MAPVK_VK_TO_VSC_EX);

  input.ki.wScan = static_cast<WORD>(resolved_scan_code & 0xFF);
  if ((resolved_scan_code & 0xFF00) != 0) {
    input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
  }
  if ((scan_code != 0 || resolved_scan_code != 0) &&
      !PreferSideSpecificVkInjection(key_code) &&
      !keep_keypad_meaning) {
    input.ki.wVk = 0;
    input.ki.dwFlags |= KEYEVENTF_SCANCODE;
  }
  return input;
}

}  // namespace crossdesk

#endif
