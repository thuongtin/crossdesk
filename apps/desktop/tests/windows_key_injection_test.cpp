// Dựng sự kiện phím cho host Windows bằng mã thật rồi đọc xem Windows sẽ hiểu nó là phím gì. Không bao giờ gọi
// SendInput và không đổi layout của phiên: layout được đọc thẳng từ bảng dữ liệu trong DLL của System32 (không dùng
// LoadKeyboardLayout, vì hàm đó thêm layout vào phiên của người dùng). Bàn phím Windows được thay bằng LandedKey.
#include <Windows.h>

#include <cstring>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "../src/device_controller/keyboard_converter.h"
#include "../src/platform/common/input/mac_typing_keys.h"
#include "../src/platform/windows/input/windows_keyboard_input.h"
#include "keyboard_layout_samples.h"

namespace {

// Phần đầu của KBDTABLES trong kbd.h của Windows SDK. MinGW không có tệp đó nên khai lại các trường cần đọc.
struct VkToCharsTable {
  const BYTE* rows;
  BYTE columns;
  BYTE row_size;
};
struct ScanToVk {
  BYTE scan_code;
  USHORT vk;
};
struct LayoutTables {
  const void* modifiers;
  const VkToCharsTable* characters;
  const void* dead_keys;
  const void* key_names;
  const void* extended_key_names;
  const void* dead_key_names;
  const USHORT* scan_to_vk;
  BYTE scan_to_vk_size;
  const ScanToVk* extended_scan_to_vk;
};
constexpr USHORT kNumpadFlag = 0x0800;     // KBDNUMPAD: nghĩa của phím tuỳ Num Lock.
constexpr uint32_t kDeadCharacter = 0xF001;  // WCH_DEAD: ký tự thật nằm ở hàng ngay sau.

int failures = 0;

template <typename... Parts>
void Fail(const Parts&... parts) {
  std::ostringstream line;
  line << std::hex << std::showbase;
  (line << ... << parts);
  std::cout << "FAIL " << line.str() << '\n';
  ++failures;
}

struct LandedKey {
  int vk = 0;
  uint32_t character = 0;
  bool dead = false;
};

class WindowsLayout {
 public:
  explicit WindowsLayout(const wchar_t* name) : module_(LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
    if (!module_) return;
    using Descriptor = const LayoutTables* (*)();
    if (const auto describe = reinterpret_cast<Descriptor>(GetProcAddress(module_, "KbdLayerDescriptor")))
      tables_ = describe();
  }
  ~WindowsLayout() {
    if (module_) FreeLibrary(module_);
  }
  bool loaded() const { return tables_ != nullptr; }

  // Windows đổi scan code thành VK theo layout, đổi tiếp phím số theo Num Lock, rồi mới tra ký tự.
  LandedKey Press(const INPUT& input, bool num_lock) const {
    LandedKey key;
    key.vk = input.ki.wVk;
    if (input.ki.dwFlags & KEYEVENTF_SCANCODE) {
      const USHORT entry = Entry(input.ki.wScan, input.ki.dwFlags & KEYEVENTF_EXTENDEDKEY);
      key.vk = entry & 0xFF;
      static const std::map<int, int> digits = {
          {VK_INSERT, VK_NUMPAD0}, {VK_END, VK_NUMPAD1},   {VK_DOWN, VK_NUMPAD2}, {VK_NEXT, VK_NUMPAD3},
          {VK_LEFT, VK_NUMPAD4},   {VK_CLEAR, VK_NUMPAD5}, {VK_RIGHT, VK_NUMPAD6}, {VK_HOME, VK_NUMPAD7},
          {VK_UP, VK_NUMPAD8},     {VK_PRIOR, VK_NUMPAD9}, {VK_DELETE, VK_DECIMAL}};
      if (num_lock && entry & kNumpadFlag && digits.count(key.vk)) key.vk = digits.at(key.vk);
    }
    for (auto table = tables_->characters; table->rows; ++table) {
      for (auto row = table->rows; row[0]; row += table->row_size) {
        if (row[0] != key.vk) continue;
        key.character = Character(row);
        if (key.character == kDeadCharacter) {
          key.dead = true;
          key.character = Character(row + table->row_size);
        }
        return key;
      }
    }
    return key;
  }

 private:
  USHORT Entry(BYTE scan_code, bool extended) const {
    if (!extended) return scan_code < tables_->scan_to_vk_size ? tables_->scan_to_vk[scan_code] : 0;
    for (auto item = tables_->extended_scan_to_vk; item->vk; ++item)
      if (item->scan_code == scan_code) return item->vk;
    return 0;
  }
  static uint32_t Character(const BYTE* row) {
    WCHAR value;
    std::memcpy(&value, row + 2, sizeof(value));  // Cột 0: không giữ phím bổ trợ nào.
    return value;
  }

  HMODULE module_;
  const LayoutTables* tables_ = nullptr;
};

INPUT Build(int vk, uint32_t scan_code, bool extended, bool down = true) {
  const INPUT input = crossdesk::BuildWindowsKeyboardInput(vk, down, scan_code, extended);
  if (input.type != INPUT_KEYBOARD || input.ki.dwExtraInfo != crossdesk::kInjectedKeyboardInputMarker ||
      !(input.ki.dwFlags & KEYEVENTF_KEYUP) != down)
    Fail("vk ", vk, " scan ", scan_code, " is not a marked key event");
  return input;
}

// Nhả phím phải trỏ đúng phím đã nhấn, nếu không phím sẽ kẹt trên host.
void ExpectSameRelease(int vk, uint32_t scan_code, bool extended) {
  const INPUT down = Build(vk, scan_code, extended, true);
  const INPUT up = Build(vk, scan_code, extended, false);
  if (down.ki.wVk != up.ki.wVk || down.ki.wScan != up.ki.wScan ||
      (down.ki.dwFlags | KEYEVENTF_KEYUP) != up.ki.dwFlags)
    Fail("vk ", vk, " scan ", scan_code, " releases another key");
}

void TestLayouts(const WindowsLayout& us) {
  for (const auto& key : crossdesk::kMacTypingKeys) {
    if (!key.scan_code) continue;
    const auto landed = us.Press(Build(0xE8, key.scan_code, false), true);
    if (landed.character != key.us_character)
      Fail("scan ", +key.scan_code, " types ", landed.character, " on a US host, expected '", key.us_character, "'");
  }
  for (const auto& sample : crossdesk::kKeyboardLayoutSamples) {
    const WindowsLayout layout(sample.windows_layout);
    if (!layout.loaded()) {
      Fail("Windows has no layout for ", sample.mac_layout);
      continue;
    }
    // VK của viewer Mac là tên phím theo vị trí US, khác hẳn phím này: chỉ scan code được quyết định.
    const auto landed = layout.Press(Build('A', sample.scan_code, false), true);
    if (landed.character != sample.character || landed.dead != sample.dead)
      Fail(sample.mac_layout, " scan ", sample.scan_code, " types ", landed.character, landed.dead ? " (dead)" : "",
           ", expected ", static_cast<uint32_t>(sample.character), sample.dead ? " (dead)" : "");
    ExpectSameRelease('A', sample.scan_code, false);
  }
}

void TestKeypad(const WindowsLayout& us) {
  // {VK khi Num Lock bật, VK khi tắt, scan code}.
  const int keys[][3] = {{VK_NUMPAD7, VK_HOME, 0x47}, {VK_NUMPAD8, VK_UP, 0x48},    {VK_NUMPAD9, VK_PRIOR, 0x49},
                         {VK_NUMPAD4, VK_LEFT, 0x4B}, {VK_NUMPAD5, VK_CLEAR, 0x4C}, {VK_NUMPAD6, VK_RIGHT, 0x4D},
                         {VK_NUMPAD1, VK_END, 0x4F},  {VK_NUMPAD2, VK_DOWN, 0x50},  {VK_NUMPAD3, VK_NEXT, 0x51},
                         {VK_NUMPAD0, VK_INSERT, 0x52}, {VK_DECIMAL, VK_DELETE, 0x53}};
  for (const auto& [digit, navigation, scan] : keys) {
    for (const bool num_lock : {false, true}) {
      const int from_mac = us.Press(Build(digit, 0, false), num_lock).vk;
      if (from_mac != digit) Fail("keypad vk ", digit, " of a Mac viewer became ", from_mac, " with Num Lock ", num_lock);
      // Viewer Windows gửi phím vật lý: VK của nó theo Num Lock của máy viewer, host phải bỏ qua và tự quyết.
      for (const int viewer_vk : {digit, navigation}) {
        const int landed = us.Press(Build(viewer_vk, scan, false), num_lock).vk;
        if (landed != (num_lock ? digit : navigation))
          Fail("physical keypad scan ", scan, " became ", landed, " with Num Lock ", num_lock);
      }
      // Phím điều hướng riêng (E0) không bao giờ thành chữ số.
      for (const uint32_t navigation_scan : {0u, static_cast<uint32_t>(scan)}) {
        if (navigation == VK_CLEAR) continue;
        const int landed = us.Press(Build(navigation, navigation_scan, navigation_scan != 0), num_lock).vk;
        if (landed != navigation) Fail("navigation vk ", navigation, " became ", landed);
      }
    }
    ExpectSameRelease(digit, 0, false);
    ExpectSameRelease(digit, scan, false);
  }
}

// Mọi phím viewer Mac gửi theo VK phải tới host đúng là VK đó, theo layout đang dùng của chính máy chạy test.
void TestEveryMacKey() {
  for (const auto& [cg_key, vk] : crossdesk::CGKeyCodeToVkCode) {
    const INPUT input = Build(vk, 0, false);
    int landed = input.ki.wVk;
    if (input.ki.dwFlags & KEYEVENTF_SCANCODE) {
      const UINT scan = input.ki.wScan | (input.ki.dwFlags & KEYEVENTF_EXTENDEDKEY ? 0xE000u : 0u);
      landed = static_cast<int>(MapVirtualKeyW(scan, MAPVK_VSC_TO_VK_EX));
    }
    if (landed != vk) Fail("vk ", vk, " of a Mac viewer became ", landed);
    ExpectSameRelease(vk, 0, false);
  }
}

void TestSpecialKeys() {
  for (const uint32_t scan : {0u, 0x45u}) {
    const INPUT pause = Build(VK_PAUSE, scan, false);
    if (pause.ki.wVk != VK_PAUSE || pause.ki.dwFlags) Fail("Pause with scan ", scan, " is another key on the host");
    ExpectSameRelease(VK_PAUSE, scan, false);
  }
  const INPUT num_lock = Build(VK_NUMLOCK, 0x45, true);
  if (num_lock.ki.wVk != VK_NUMLOCK || num_lock.ki.dwFlags != KEYEVENTF_EXTENDEDKEY) Fail("Num Lock is another key");
  const std::pair<int, bool> modifiers[] = {{VK_LSHIFT, false}, {VK_RSHIFT, false}, {VK_LCONTROL, false},
                                            {VK_RCONTROL, true}, {VK_LMENU, false},  {VK_RMENU, true},
                                            {VK_LWIN, true},     {VK_RWIN, true}};
  for (const auto& [vk, extended] : modifiers) {
    const INPUT input = Build(vk, 0, false);
    if (input.ki.wVk != vk || !(input.ki.dwFlags & KEYEVENTF_EXTENDEDKEY) == extended)
      Fail("modifier ", vk, " lost its side");
    ExpectSameRelease(vk, 0, false);
  }
  // VK_PACKET: scan code là một đơn vị UTF-16, phải tới nguyên vẹn kể cả khi byte cao khác 0 (chữ có dấu).
  for (unsigned unit = 1; unit < 0x10000; ++unit) {
    const INPUT input = Build(VK_PACKET, unit, false);
    if (input.ki.wVk || input.ki.wScan != unit || input.ki.dwFlags != KEYEVENTF_UNICODE) {
      Fail("packet unit ", unit, " was changed");
      break;
    }
  }
}

}  // namespace

int main() {
  const WindowsLayout us(L"KBDUS.DLL");
  if (!us.loaded()) {
    std::cout << "FAIL cannot read the US layout of Windows\n";
    return 1;
  }
  TestLayouts(us);
  TestKeypad(us);
  TestEveryMacKey();
  TestSpecialKeys();
  if (failures) return 1;
  std::cout << "windows_key_injection_test passed\n";
  return 0;
}
