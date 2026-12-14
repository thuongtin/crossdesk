#ifndef _MACOS_KEY_EVENT_H_
#define _MACOS_KEY_EVENT_H_

#include <ApplicationServices/ApplicationServices.h>

#include "../mac_injected_event.h"

namespace crossdesk {

// Cờ cho biết loại phím (keypad, phím chức năng, Help), không phải phím bổ trợ đang giữ. macOS so cả các cờ
// này khi tìm phím tắt hệ thống: F11 (Show Desktop), Ctrl+F2 và Ctrl+mũi tên đều đòi cờ SecondaryFn.
inline constexpr CGEventFlags kMacKeyClassFlags =
    kCGEventFlagMaskNumericPad | kCGEventFlagMaskSecondaryFn | kCGEventFlagMaskHelp;

// Hỏi chính Quartz thay vì chép một bảng. Nguồn riêng để phím fn mà người ngồi tại máy đang giữ không lẫn vào.
inline CGEventFlags MacKeyClassFlags(CGKeyCode key) {
  CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStatePrivate);
  CGEventRef event = CGEventCreateKeyboardEvent(source, key, true);
  if (source) CFRelease(source);
  if (!event) return 0;
  const CGEventFlags flags = CGEventGetFlags(event) & kMacKeyClassFlags;
  CFRelease(event);
  return flags;
}

// Dựng sự kiện phím sẽ tiêm vào máy, chưa gửi. `held` là phím bổ trợ viewer đang giữ cùng trạng thái Caps Lock:
// gán thẳng nó bằng CGEventSetFlags sẽ xoá mất cờ loại phím ở trên.
inline CGEventRef CreateMacKeyEvent(CGKeyCode key, bool down, CGEventFlags held) {
  CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
  if (!source) return nullptr;
  CGEventRef event = CGEventCreateKeyboardEvent(source, key, down);
  CFRelease(source);
  if (!event) return nullptr;
  CGEventSetFlags(event, held | MacKeyClassFlags(key));
  CGEventSetIntegerValueField(event, kCGEventSourceUserData, kCrossDeskInjectedEvent);
  return event;
}

}  // namespace crossdesk

#endif
