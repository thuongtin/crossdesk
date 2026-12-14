#ifndef CROSSDESK_MACOS_TYPED_TEXT_H_
#define CROSSDESK_MACOS_TYPED_TEXT_H_

#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>

#include <algorithm>
#include <iterator>
#include <string>

namespace crossdesk {

// Cờ phím bổ trợ mà UCKeyTranslate hiểu (theo Carbon). Không thể dịch phải CGEventFlags: ở đó Caps Lock rơi
// đúng vào bit của Command, nên chữ gõ khi bật Caps Lock sẽ ra chữ thường.
inline UInt32 MacLayoutModifiers(CGEventFlags flags) {
  UInt32 modifiers = 0;
  if (flags & kCGEventFlagMaskShift) modifiers |= shiftKey >> 8;
  if (flags & kCGEventFlagMaskAlphaShift) modifiers |= alphaLock >> 8;
  if (flags & kCGEventFlagMaskAlternate) modifiers |= optionKey >> 8;
  return modifiers;
}

// Rỗng khi chuỗi bắt đầu bằng ký tự điều khiển hoặc mã phím chức năng (0xF700-0xF8FF) của AppKit.
inline std::string MacTypedUtf8(const UniChar* chars, UniCharCount count) {
  if (!count || chars[0] < 0x20 || (chars[0] >= 0x7f && chars[0] < 0xa0) ||
      (chars[0] >= 0xf700 && chars[0] <= 0xf8ff)) return {};
  const auto string = CFStringCreateWithCharacters(nullptr, chars, static_cast<CFIndex>(count));
  if (!string) return {};
  std::string utf8(count * 3 + 1, '\0');
  const bool valid = CFStringGetCString(string, utf8.data(), static_cast<CFIndex>(utf8.size()),
                                        kCFStringEncodingUTF8);
  CFRelease(string);
  if (!valid) return {};
  utf8.resize(utf8.find('\0'));
  return utf8;
}

// Bộ gõ chạy ngoài hệ thống (kiểu OpenKey, EVKey, GoTiengViet) và công cụ gõ tắt gửi chữ đã ghép bằng một
// phím bất kỳ, thường là mã 0, kèm chuỗi Unicode. Với sự kiện đó mã phím vô nghĩa, chỉ chuỗi mới đúng. Trả về
// rỗng cho phím thật và cho phím giả vẫn gõ đúng chữ in trên phím của nó.
inline std::string MacToolText(CGEventRef event, CGKeyCode key, const UCKeyboardLayout* layout) {
  if (!CGEventGetIntegerValueField(event, kCGEventSourceUnixProcessID)) return {};  // Bàn phím thật.
  const auto flags = CGEventGetFlags(event);
  if (flags & (kCGEventFlagMaskCommand | kCGEventFlagMaskControl | kCGEventFlagMaskSecondaryFn |
               kCGEventFlagMaskNumericPad)) return {};
  UniChar chars[64];
  UniCharCount count = 0;
  CGEventKeyboardGetUnicodeString(event, std::size(chars), &count, chars);
  count = std::min<UniCharCount>(count, std::size(chars));
  const auto text = MacTypedUtf8(chars, count);
  if (text.empty() || !layout) return text;
  const auto keyboard = static_cast<UInt32>(CGEventGetIntegerValueField(event, kCGKeyboardEventKeyboardType));
  for (const auto modifiers : {MacLayoutModifiers(flags), UInt32{0}}) {
    UInt32 dead_key_state = 0;
    UniChar printed[8];
    UniCharCount printed_count = 0;
    if (UCKeyTranslate(layout, key, kUCKeyActionDown, modifiers, keyboard, kUCKeyTranslateNoDeadKeysMask,
                       &dead_key_state, std::size(printed), &printed_count, printed) == noErr &&
        std::equal(chars, chars + count, printed, printed + printed_count)) return {};
  }
  return text;
}

}  // namespace crossdesk

#endif  // CROSSDESK_MACOS_TYPED_TEXT_H_
