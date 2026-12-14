#ifndef _MAC_TYPING_KEYS_H_
#define _MAC_TYPING_KEYS_H_

#include <cstddef>
#include <cstdint>

namespace crossdesk {

// Một phím gõ chữ của bàn phím Mac: scan code set 1 của phím PC nằm cùng vị trí, và ký tự không Shift
// của phím đó ở layout US (cũng là ký tự mà mã VK trong CGKeyCodeToVkCode đại diện).
struct MacTypingKey {
  uint8_t scan_code;
  char us_character;
};

// Chỉ số là CGKeyCode. Ô {0, 0} là phím không gõ ra chữ (Return, Tab, Space) hoặc không có vị trí cố định
// trên bàn phím PC (0x0A, phím dư của bàn phím ISO, xem MacKeyScanCode).
inline constexpr MacTypingKey kMacTypingKeys[] = {
    {0x1E, 'a'},  {0x1F, 's'}, {0x20, 'd'},  {0x21, 'f'}, {0x23, 'h'}, {0x22, 'g'}, {0x2C, 'z'},
    {0x2D, 'x'},  {0x2E, 'c'}, {0x2F, 'v'},  {0, 0},      {0x30, 'b'}, {0x10, 'q'}, {0x11, 'w'},
    {0x12, 'e'},  {0x13, 'r'}, {0x15, 'y'},  {0x14, 't'}, {0x02, '1'}, {0x03, '2'}, {0x04, '3'},
    {0x05, '4'},  {0x07, '6'}, {0x06, '5'},  {0x0D, '='}, {0x0A, '9'}, {0x08, '7'}, {0x0C, '-'},
    {0x09, '8'},  {0x0B, '0'}, {0x1B, ']'},  {0x18, 'o'}, {0x16, 'u'}, {0x1A, '['}, {0x17, 'i'},
    {0x19, 'p'},  {0, 0},      {0x26, 'l'},  {0x24, 'j'}, {0x28, '\''}, {0x25, 'k'}, {0x27, ';'},
    {0x2B, '\\'}, {0x33, ','}, {0x35, '/'},  {0x31, 'n'}, {0x32, 'm'}, {0x34, '.'}, {0, 0},
    {0, 0},       {0x29, '`'},
};

inline constexpr int kMacGraveKey = 0x32;
inline constexpr int kMacIsoSectionKey = 0x0A;
inline constexpr uint32_t kPcGraveScanCode = 0x29;
inline constexpr uint32_t kPcIsoScanCode = 0x56;

inline constexpr MacTypingKey LookupMacTypingKey(int key_code) {
  return key_code >= 0 && static_cast<size_t>(key_code) < sizeof(kMacTypingKeys) / sizeof(*kMacTypingKeys)
             ? kMacTypingKeys[key_code]
             : MacTypingKey{0, 0};
}

}  // namespace crossdesk

#endif
