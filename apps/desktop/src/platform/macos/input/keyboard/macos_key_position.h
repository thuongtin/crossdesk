#ifndef _MACOS_KEY_POSITION_H_
#define _MACOS_KEY_POSITION_H_

#include <Carbon/Carbon.h>

#include <cstdint>

#include "mac_typing_keys.h"

namespace crossdesk {

// Ký tự của phím khi không giữ phím bổ trợ nào; phím chết trả về chính dấu của nó.
inline UniChar MacKeyBaseCharacter(CGKeyCode key, const UCKeyboardLayout* layout, UInt32 keyboard_type) {
  if (!layout) return 0;
  UInt32 dead_key_state = 0;
  UniChar characters[4]{};
  UniCharCount count = 0;
  const OSStatus status =
      UCKeyTranslate(layout, key, kUCKeyActionDown, 0, keyboard_type, kUCKeyTranslateNoDeadKeysMask,
                     &dead_key_state, 4, &count, characters);
  return status == noErr && count ? characters[0] : 0;
}

// Scan code gửi kèm mã VK của một phím gõ chữ, hoặc 0 khi chỉ mã VK là đủ.
//
// Mã VK của viewer Mac là tên phím ở layout US. Layout của viewer cho phím đúng ký tự đó thì host tự tìm
// được phím từ mã VK, như trước nay. Layout khác (AZERTY, QWERTZ, phím có dấu) thì mã VK chỉ nhầm phím:
// host layout Pháp nhận VK_Q cho phím "a" và gõ ra "q". Khi đó gửi vị trí phím, đúng như hook bàn phím của
// viewer Windows vẫn làm.
inline uint32_t MacKeyScanCode(CGKeyCode key, const UCKeyboardLayout* layout, UInt32 keyboard_type) {
  if (!layout) return 0;
  // Bàn phím ISO của Apple đặt phím "<" ở mã 0x32 và phím cạnh số 1 ở mã 0x0A; bàn phím PC thì ngược lại.
  const bool angle_bracket_on_grave_key = MacKeyBaseCharacter(kMacGraveKey, layout, keyboard_type) == '<';
  if (key == kMacIsoSectionKey) return angle_bracket_on_grave_key ? kPcGraveScanCode : kPcIsoScanCode;
  if (key == kMacGraveKey && angle_bracket_on_grave_key) return kPcIsoScanCode;
  const MacTypingKey typing = LookupMacTypingKey(key);
  if (!typing.scan_code) return 0;
  const UniChar character = MacKeyBaseCharacter(key, layout, keyboard_type);
  return character && character != static_cast<UniChar>(typing.us_character) ? typing.scan_code : 0;
}

}  // namespace crossdesk

#endif
