// Chạy mã tiêm phím và mã bắt phím thật của macOS mà không gửi sự kiện nào: CGEventPost và thao tác đổi đèn
// Caps Lock được thay bằng bản ghi lại, nên test an toàn trên máy đang có người dùng. Layout bàn phím chỉ được
// đọc từ danh sách có sẵn của macOS, không bao giờ được chọn hay bật.
#include <Carbon/Carbon.h>
#include <IOKit/hidsystem/IOHIDLib.h>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace recorder {

struct PostedKey {
  CGKeyCode key;
  bool down;
  CGEventFlags flags;
  int64_t marker;
};

std::vector<PostedKey> posted;
CGEventFlags session_flags = 0;

void Post(CGEventTapLocation, CGEventRef event) {
  posted.push_back({static_cast<CGKeyCode>(CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode)),
                    CGEventGetType(event) == kCGEventKeyDown, CGEventGetFlags(event),
                    CGEventGetIntegerValueField(event, kCGEventSourceUserData)});
}

CGEventFlags FlagsState(CGEventSourceStateID) { return session_flags; }

kern_return_t SetLock(io_connect_t, int, bool) { return KERN_FAILURE; }

}  // namespace recorder

#define CGEventPost recorder::Post
#define CGEventSourceFlagsState recorder::FlagsState
#define IOHIDSetModifierLockState recorder::SetLock
#define _RD_LOG_H_
#define LOG_ERROR(...) ((void)0)
#include "../src/platform/macos/input/keyboard/keyboard_capturer.cpp"
#include "keyboard_layout_samples.h"

namespace {

constexpr CGEventFlags kFn = kCGEventFlagMaskSecondaryFn;
constexpr CGEventFlags kPad = kCGEventFlagMaskNumericPad;
constexpr UInt32 kAnsiKeyboard = 40;
constexpr UInt32 kIsoKeyboard = 41;

int failures = 0;

template <typename... Parts>
void Fail(const Parts&... parts) {
  std::ostringstream line;
  line << std::hex << std::showbase;
  (line << ... << parts);
  std::cout << "FAIL " << line.str() << '\n';
  ++failures;
}

// Cờ loại phím theo tài liệu NSEventModifierFlags: function là F1.., mũi tên, Home, End, Page Up/Down, Delete tiến,
// Clear, Help và phím Apple riêng; numericPad là bàn phím số và mũi tên; help là phím Help/Insert.
std::map<int, CGEventFlags> DocumentedClassFlags() {
  std::map<int, CGEventFlags> flags;
  for (int vk = 0x70; vk <= 0x83; ++vk) flags[vk] = kFn;                              // F1-F20
  for (int vk : {0x21, 0x22, 0x23, 0x24, 0x2E, 0x2C, 0x91, 0x13, 0x90}) flags[vk] = kFn;  // điều hướng, F13-F15, Clear
  for (int vk : {crossdesk::kVkMacMissionControl, crossdesk::kVkMacLaunchpad}) flags[vk] = kFn;
  for (int vk = 0x60; vk <= 0x69; ++vk) flags[vk] = kPad;                             // Numpad 0-9
  for (int vk : {0x6A, 0x6B, 0x6D, 0x6E, 0x6F}) flags[vk] = kPad;                      // * + - . /
  for (int vk = 0x25; vk <= 0x28; ++vk) flags[vk] = kPad | kFn;                       // mũi tên
  flags[0x2D] = kFn | kCGEventFlagMaskHelp;                                          // Insert/Help
  return flags;
}

void TestInjectedFlags() {
  const auto documented = DocumentedClassFlags();
  const std::vector<std::pair<int, CGEventFlags>> modifiers = {
      {0xA2, kCGEventFlagMaskControl}, {0xA0, kCGEventFlagMaskShift},
      {0xA4, kCGEventFlagMaskAlternate}, {0x5B, kCGEventFlagMaskCommand}};
  for (const auto& [vk, cg_key] : crossdesk::vkCodeToCGKeyCode) {
    if (crossdesk::IsKeyboardModifier(vk) || vk == 0x14) continue;
    // VK_F13..F15 và phím Apple nằm cùng mã với Print Screen, Scroll Lock, Pause nên cờ giống nhau. F20 và phím
    // menu ngữ cảnh không có trong tài liệu: chỉ đòi giữ đúng cờ Quartz đặt.
    const auto found = documented.find(vk);
    const CGEventFlags expected_class = vk == 0x83 || vk == 0x5D ? crossdesk::MacKeyClassFlags(cg_key)
                                        : found == documented.end() ? 0 : found->second;
    for (unsigned held = 0; held < 32; ++held) {
      crossdesk::PlatformKeyboardCapturer host;
      recorder::session_flags = held & 16 ? kCGEventFlagMaskAlphaShift : 0;
      CGEventFlags expected = expected_class | recorder::session_flags;
      for (unsigned bit = 0; bit < modifiers.size(); ++bit) {
        if (!(held >> bit & 1)) continue;
        host.SendKeyboardCommand(modifiers[bit].first, true);
        expected |= modifiers[bit].second;
      }
      for (const bool down : {true, false}) {
        recorder::posted.clear();
        if (host.SendKeyboardCommand(vk, down) != 0 || recorder::posted.empty()) {
          Fail("vk ", vk, " was not injected");
          continue;
        }
        const auto& event = recorder::posted.front();
        if (event.key != cg_key || event.down != down) Fail("vk ", vk, " became key ", event.key);
        if (event.flags != expected)
          Fail("vk ", vk, down ? " down" : " up", " has flags ", event.flags, ", expected ", expected);
        if (event.marker != crossdesk::kCrossDeskInjectedEvent) Fail("vk ", vk, " lost the injected marker");
      }
    }
  }
  recorder::session_flags = 0;

  // Enter của bàn phím số dùng chung VK_RETURN, phân biệt bằng scan code mở rộng.
  crossdesk::PlatformKeyboardCapturer host;
  for (const bool keypad : {false, true}) {
    recorder::posted.clear();
    host.SendKeyboardCommand(0x0D, true, 0x1C, keypad);
    const CGKeyCode key = keypad ? kVK_ANSI_KeypadEnter : kVK_Return;
    if (recorder::posted.size() != 1 || recorder::posted[0].key != key ||
        recorder::posted[0].flags != (keypad ? kPad : 0))
      Fail(keypad ? "keypad Enter" : "Enter", " is wrong");
  }
}

// Chuỗi phím ngẫu nhiên: cờ bổ trợ trên mỗi sự kiện phải đúng bằng những phím bổ trợ đang giữ, nhả hết thì hết cờ.
void TestModifiersNeverStick(unsigned seeds) {
  const std::map<int, CGEventFlags> modifiers = {
      {0xA0, kCGEventFlagMaskShift},     {0xA1, kCGEventFlagMaskShift},     {0xA2, kCGEventFlagMaskControl},
      {0xA3, kCGEventFlagMaskControl},   {0xA4, kCGEventFlagMaskAlternate}, {0xA5, kCGEventFlagMaskAlternate},
      {0x5B, kCGEventFlagMaskCommand},   {0x5C, kCGEventFlagMaskCommand}};
  const CGEventFlags mask = kCGEventFlagMaskShift | kCGEventFlagMaskControl | kCGEventFlagMaskAlternate |
                            kCGEventFlagMaskCommand;
  std::vector<int> keys;
  for (const auto& [vk, flag] : modifiers) keys.push_back(vk);
  for (int vk : {0x25, 0x27, 0x41, 0x70, 0x7A, 0x24}) keys.push_back(vk);
  for (unsigned seed = 1; seed <= seeds; ++seed) {
    std::mt19937 random(seed);
    crossdesk::PlatformKeyboardCapturer host;
    std::map<int, bool> down;
    const auto step = [&](int vk) {
      down[vk] = !down[vk];
      recorder::posted.clear();
      host.SendKeyboardCommand(vk, down[vk]);
      CGEventFlags expected = 0;
      for (const auto& [modifier, flag] : modifiers)
        if (down[modifier]) expected |= flag;
      if (recorder::posted.empty() || (recorder::posted[0].flags & mask) != expected)
        Fail("seed ", std::dec, seed, std::hex, ": wrong modifiers after vk ", vk);
    };
    for (int index = 0; index < 60 && !failures; ++index) step(keys[random() % keys.size()]);
    for (const int vk : keys)
      if (down[vk]) step(vk);
  }
}

class Layouts {
 public:
  Layouts() : list_(TISCreateInputSourceList(nullptr, true)) {}
  ~Layouts() {
    if (list_) CFRelease(list_);
  }
  const UCKeyboardLayout* Find(const std::string& id) const {
    for (CFIndex index = 0; list_ && index < CFArrayGetCount(list_); ++index) {
      auto source = static_cast<TISInputSourceRef>(const_cast<void*>(CFArrayGetValueAtIndex(list_, index)));
      auto name = static_cast<CFStringRef>(TISGetInputSourceProperty(source, kTISPropertyInputSourceID));
      char text[256];
      if (!name || !CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8) || id != text) continue;
      auto data = static_cast<CFDataRef>(TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData));
      return data ? reinterpret_cast<const UCKeyboardLayout*>(CFDataGetBytePtr(data)) : nullptr;
    }
    return nullptr;
  }

 private:
  CFArrayRef list_;
};

// Phím chết không ra chữ ngay mà để lại trạng thái chờ.
bool IsDeadKey(CGKeyCode key, const UCKeyboardLayout* layout) {
  UInt32 dead_key_state = 0;
  UniChar characters[4];
  UniCharCount count = 0;
  UCKeyTranslate(layout, key, kUCKeyActionDown, 0, kIsoKeyboard, 0, &dead_key_state, 4, &count, characters);
  return !count && dead_key_state;
}

void TestScanCodes() {
  const Layouts layouts;
  const auto us = layouts.Find("com.apple.keylayout.US");
  if (!us) return Fail("macOS has no US layout data");
  for (const UInt32 keyboard : {kAnsiKeyboard, kIsoKeyboard}) {
    for (int key = 0; key < 0x80; ++key) {
      const auto typing = crossdesk::LookupMacTypingKey(key);
      if (typing.scan_code &&
          crossdesk::MacKeyBaseCharacter(key, us, keyboard) != static_cast<UniChar>(typing.us_character))
        Fail("key ", key, " is not '", typing.us_character, "' on the US layout");
      // Viewer layout US phải gửi y như bản cũ để host cũ và host có layout khác không đổi hành vi.
      const uint32_t expected = key == crossdesk::kMacIsoSectionKey ? crossdesk::kPcIsoScanCode : 0;
      if (crossdesk::MacKeyScanCode(key, us, keyboard) != expected)
        Fail("key ", key, " of a US layout must keep being sent by its VK only");
      if (crossdesk::MacKeyScanCode(key, nullptr, keyboard) != 0) Fail("key ", key, " has a scan code without a layout");
    }
  }

  for (const auto& sample : crossdesk::kKeyboardLayoutSamples) {
    const auto layout = layouts.Find(sample.mac_layout);
    if (!layout) {
      Fail("macOS has no layout ", sample.mac_layout);
      continue;
    }
    int matches = 0;
    for (int key = 0; key <= kVK_ANSI_Grave; ++key) {
      if (key == kVK_Return || key == kVK_Tab || key == kVK_Space) continue;
      if (crossdesk::MacKeyBaseCharacter(key, layout, kIsoKeyboard) != sample.character ||
          IsDeadKey(key, layout) != sample.dead)
        continue;
      ++matches;
      const uint32_t scan_code = crossdesk::MacKeyScanCode(key, layout, kIsoKeyboard);
      if (scan_code != sample.scan_code)
        Fail(sample.mac_layout, " character ", static_cast<uint32_t>(sample.character), " sent scan code ", scan_code,
             ", expected ", sample.scan_code);
    }
    if (matches != 1) Fail(sample.mac_layout, " character ", static_cast<uint32_t>(sample.character), " on ", matches, " keys");
  }
}

std::vector<crossdesk::KeyboardInput> captured;

void Capture(int key, bool down, uint32_t scan, bool extended, void*) {
  captured.push_back({key, down, scan, extended});
}

// Viewer Mac gửi phím F, phím Mission Control, phím ISO, và host Mac nhận lại đúng phím đó.
// Riêng phím = trên bàn phím số và phím , bàn phím số của JIS: Windows không có mã VK riêng nên upstream
// gửi chúng bằng VK của phím chính (VK_OEM_PLUS, VK_OEM_COMMA), host Mac nhận phím chính cùng ký tự.
void TestCaptureRoundTrip() {
  const std::map<int, int> shared_vk_keys = {{kVK_ANSI_KeypadEquals, kVK_ANSI_Equal},
                                             {kVK_JIS_KeypadComma, kVK_ANSI_Comma}};
  for (const auto& [cg_key, vk] : crossdesk::CGKeyCodeToVkCode) {
    if (crossdesk::IsKeyboardModifier(vk) || vk == 0x14) continue;
    crossdesk::PlatformKeyboardCapturer viewer;
    crossdesk::PlatformKeyboardCapturer host;
    crossdesk::g_on_key_action = Capture;  // Destructor của vòng trước đã gỡ callback.
    captured.clear();
    recorder::posted.clear();
    for (const bool down : {true, false}) {
      CGEventRef event = CGEventCreateKeyboardEvent(nullptr, static_cast<CGKeyCode>(cg_key), down);
      CGEventSetFlags(event, 0);
      if (crossdesk::eventCallback(nullptr, CGEventGetType(event), event, &viewer) != nullptr)
        Fail("key ", cg_key, " also reached the viewer's own desktop");
      CFRelease(event);
    }
    if (captured.size() != 2 || !captured[0].is_down || captured[1].is_down ||
        captured[0].scan_code != captured[1].scan_code || captured[0].extended != captured[1].extended) {
      Fail("key ", cg_key, " was not captured as one press");
      continue;
    }
    for (const auto& input : captured)
      host.SendKeyboardCommand(input.key_code, input.is_down, input.scan_code, input.extended);
    const auto shared = shared_vk_keys.find(cg_key);
    const int expected = shared == shared_vk_keys.end() ? cg_key : shared->second;
    if (recorder::posted.size() < 2 || recorder::posted[0].key != expected || recorder::posted[1].key != expected)
      Fail("key ", cg_key, " became another key on a Mac host");
  }
  crossdesk::g_on_key_action = nullptr;
}

}  // namespace

int main() {
  const unsigned seeds = std::getenv("CROSSDESK_VERIFY_LONG") ? 5000 : 200;
  TestInjectedFlags();
  TestModifiersNeverStick(seeds);
  TestScanCodes();
  TestCaptureRoundTrip();
  if (failures) return 1;
  std::cout << "macos_key_event_test passed\n";
  return 0;
}
