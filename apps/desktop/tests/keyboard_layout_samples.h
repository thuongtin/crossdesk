#ifndef _KEYBOARD_LAYOUT_SAMPLES_H_
#define _KEYBOARD_LAYOUT_SAMPLES_H_

#include <cstdint>

namespace crossdesk {

// Một phím gõ ra cùng ký tự ở layout của máy Mac và layout cùng nước của Windows, và scan code của nó trên bàn
// phím PC. Hai test dùng chung bảng này, mỗi bên đối chiếu với dữ liệu layout của chính hệ điều hành đó:
// macos_key_event_test đòi viewer Mac gửi đúng scan code khi người dùng bấm phím mang ký tự đó, còn
// windows_key_injection_test đòi scan code đó gõ ra đúng ký tự ấy trên host Windows.
struct KeyboardLayoutSample {
  const char* mac_layout;         // Input source ID.
  const wchar_t* windows_layout;  // DLL layout trong System32.
  char16_t character;             // Ký tự khi không giữ Shift.
  bool dead;                      // Phím chết: chờ phím sau rồi mới ra chữ có dấu.
  uint32_t scan_code;
};

#define CROSSDESK_FRENCH "com.apple.keylayout.French-PC", L"KBDFR.DLL"
#define CROSSDESK_GERMAN "com.apple.keylayout.German", L"KBDGR.DLL"
#define CROSSDESK_SPANISH "com.apple.keylayout.Spanish-ISO", L"KBDSP.DLL"

inline constexpr KeyboardLayoutSample kKeyboardLayoutSamples[] = {
    {CROSSDESK_FRENCH, u'a', false, 0x10},       {CROSSDESK_FRENCH, u'z', false, 0x11},
    {CROSSDESK_FRENCH, u'q', false, 0x1E},       {CROSSDESK_FRENCH, u'w', false, 0x2C},
    {CROSSDESK_FRENCH, u'm', false, 0x27},       {CROSSDESK_FRENCH, u',', false, 0x32},
    {CROSSDESK_FRENCH, u'&', false, 0x02},       {CROSSDESK_FRENCH, u'é', false, 0x03},
    {CROSSDESK_FRENCH, u'à', false, 0x0B},  {CROSSDESK_FRENCH, u'^', true, 0x1A},
    {CROSSDESK_FRENCH, u'²', false, 0x29},  {CROSSDESK_FRENCH, u'<', false, 0x56},
    {CROSSDESK_GERMAN, u'z', false, 0x15},       {CROSSDESK_GERMAN, u'y', false, 0x2C},
    {CROSSDESK_GERMAN, u'ü', false, 0x1A},  {CROSSDESK_GERMAN, u'ö', false, 0x27},
    {CROSSDESK_GERMAN, u'ä', false, 0x28},  {CROSSDESK_GERMAN, u'ß', false, 0x0C},
    {CROSSDESK_GERMAN, u'#', false, 0x2B},       {CROSSDESK_GERMAN, u'-', false, 0x35},
    {CROSSDESK_GERMAN, u'´', true, 0x0D},   {CROSSDESK_GERMAN, u'^', true, 0x29},
    {CROSSDESK_GERMAN, u'<', false, 0x56},       {CROSSDESK_SPANISH, u'ñ', false, 0x27},
    {CROSSDESK_SPANISH, u'¡', false, 0x0D}, {CROSSDESK_SPANISH, u'`', true, 0x1A},
    {CROSSDESK_SPANISH, u'ç', false, 0x2B}, {CROSSDESK_SPANISH, u'º', false, 0x29},
    {CROSSDESK_SPANISH, u'<', false, 0x56},
};

#undef CROSSDESK_FRENCH
#undef CROSSDESK_GERMAN
#undef CROSSDESK_SPANISH

}  // namespace crossdesk

#endif
