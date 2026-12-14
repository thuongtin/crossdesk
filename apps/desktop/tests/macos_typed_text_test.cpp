// Chạy mã bắt phím thật của macOS với sự kiện tự dựng, không gửi sự kiện nào: bộ gõ chạy ngoài hệ thống (gửi chữ
// đã ghép kèm một mã phím bất kỳ), phím chết và Caps Lock. Layout chỉ được đọc từ danh sách có sẵn của macOS,
// không bao giờ được chọn hay bật, nên test an toàn trên máy đang có người dùng.
#include <Carbon/Carbon.h>
#include <unistd.h>

#include <cstdlib>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace sample_layout {

std::string id;

// Thay cho layout đang dùng của máy chạy test.
TISInputSourceRef Copy() {
  const auto list = TISCreateInputSourceList(nullptr, true);
  TISInputSourceRef result = nullptr;
  for (CFIndex index = 0; list && !result && index < CFArrayGetCount(list); ++index) {
    const auto source = static_cast<TISInputSourceRef>(const_cast<void*>(CFArrayGetValueAtIndex(list, index)));
    const auto name = static_cast<CFStringRef>(TISGetInputSourceProperty(source, kTISPropertyInputSourceID));
    char text[256];
    if (name && CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8) && id == text)
      result = static_cast<TISInputSourceRef>(const_cast<void*>(CFRetain(source)));
  }
  if (list) CFRelease(list);
  return result;
}

}  // namespace sample_layout

#define TISCopyCurrentKeyboardLayoutInputSource sample_layout::Copy
#define _RD_LOG_H_
#define LOG_ERROR(...) ((void)0)
#include "../src/platform/macos/input/keyboard/keyboard_capturer.cpp"

namespace {

using crossdesk::KeyboardLayoutMode;

int failures = 0;

// Một việc viewer gửi đi: phím (key khác 0) hoặc chữ.
struct Sent {
  int key = 0;
  bool down = false;
  std::string text;
  bool operator==(const Sent& other) const {
    return key == other.key && down == other.down && text == other.text;
  }
};

Sent Down(int key) { return {key, true, {}}; }
Sent Up(int key) { return {key, false, {}}; }
Sent Text(std::string text) { return {0, false, std::move(text)}; }

std::string Describe(const std::vector<Sent>& events) {
  std::ostringstream line;
  for (const auto& event : events) {
    if (event.key) line << " 0x" << std::hex << event.key << (event.down ? "v" : "^");
    else line << " \"" << event.text << '"';
  }
  return line.str();
}

class Viewer {
 public:
  explicit Viewer(KeyboardLayoutMode mode, const std::string& layout = "com.apple.keylayout.US") {
    sample_layout::id = layout;
    capturer_.SetLayoutMode(mode);
    capturer_.SetTextCallback([this](std::string text) { sent_.push_back(Text(std::move(text))); });
    crossdesk::g_user_ptr = this;
    crossdesk::g_on_key_action = [](int key, bool down, uint32_t, bool, void* self) {
      static_cast<Viewer*>(self)->sent_.push_back({key, down, {}});
    };
  }

  // Phím của bàn phím thật: macOS ghi tiến trình gửi là 0.
  void Key(CGKeyCode key, bool down, CGEventFlags flags = 0) { Deliver(key, down, flags, {}, 0); }
  void Tap(CGKeyCode key, CGEventFlags flags = 0) {
    Key(key, true, flags);
    Key(key, false, flags);
  }
  // Phím do một tiến trình khác gửi, có thể kèm chuỗi Unicode.
  void Tool(CGKeyCode key, bool down, const std::u16string& text = {}, CGEventFlags flags = 0) {
    Deliver(key, down, flags, text, getpid());
  }
  void ToolTap(CGKeyCode key, const std::u16string& text = {}, CGEventFlags flags = 0) {
    Tool(key, true, text, flags);
    Tool(key, false, text, flags);
  }
  void Modifier(CGKeyCode key, CGEventFlags flags) {
    CGEventRef event = CGEventCreateKeyboardEvent(nullptr, key, true);
    CGEventSetType(event, kCGEventFlagsChanged);
    CGEventSetIntegerValueField(event, kCGEventSourceUnixProcessID, 0);
    CGEventSetFlags(event, flags);
    crossdesk::eventCallback(nullptr, kCGEventFlagsChanged, event, &capturer_);
    CFRelease(event);
  }

  const std::vector<Sent>& sent() const { return sent_; }
  bool leaked() const { return leaked_; }

  void Expect(const std::string& name, const std::vector<Sent>& expected) {
    if (leaked_) {
      std::cout << "FAIL " << name << ": a key also reached the viewer's own desktop\n";
      ++failures;
    }
    if (sent_ != expected) {
      std::cout << "FAIL " << name << ": sent" << Describe(sent_) << ", expected" << Describe(expected) << '\n';
      ++failures;
    }
    sent_.clear();
    leaked_ = false;
  }

 private:
  void Deliver(CGKeyCode key, bool down, CGEventFlags flags, const std::u16string& text, int64_t process) {
    CGEventRef event = CGEventCreateKeyboardEvent(nullptr, key, down);
    CGEventSetFlags(event, flags);
    CGEventSetIntegerValueField(event, kCGEventSourceUnixProcessID, process);
    if (!text.empty())
      CGEventKeyboardSetUnicodeString(event, text.size(), reinterpret_cast<const UniChar*>(text.data()));
    if (crossdesk::eventCallback(nullptr, CGEventGetType(event), event, &capturer_) != nullptr) leaked_ = true;
    CFRelease(event);
  }

  std::vector<Sent> sent_;
  bool leaked_ = false;
  crossdesk::PlatformKeyboardCapturer capturer_;
};

constexpr int kVkBack = 0x08;
constexpr int kVkLeftShift = 0xA0;
constexpr int kVkLeftCommand = 0x5B;
constexpr CGEventFlags kShift = kCGEventFlagMaskShift | 0x2;  // NX_DEVICELSHIFTKEYMASK.
constexpr CGEventFlags kCommand = kCGEventFlagMaskCommand | 0x8;

void TestToolText() {
  for (const auto mode : {KeyboardLayoutMode::Physical, KeyboardLayoutMode::Text}) {
    const std::string name = mode == KeyboardLayoutMode::Text ? "text mode: " : "physical mode: ";
    const bool text_mode = mode == KeyboardLayoutMode::Text;
    Viewer viewer(mode);

    // "viet" gõ bằng phím, rồi bộ gõ xoá hai chữ và gửi lại "ệt" trên mã phím 0.
    for (const auto key : {kVK_ANSI_V, kVK_ANSI_I, kVK_ANSI_E, kVK_ANSI_T}) viewer.Tap(key);
    viewer.ToolTap(kVK_Delete);
    viewer.ToolTap(kVK_Delete);
    viewer.ToolTap(0, u"ệt");
    const std::vector<Sent> word = text_mode
        ? std::vector<Sent>{Text("v"), Text("i"), Text("e"), Text("t")}
        : std::vector<Sent>{Down('V'), Up('V'), Down('I'), Up('I'), Down('E'), Up('E'), Down('T'), Up('T')};
    auto expected = word;
    for (const auto& event : {Down(kVkBack), Up(kVkBack), Down(kVkBack), Up(kVkBack), Text("ệt")})
      expected.push_back(event);
    viewer.Expect(name + "erase and retype", expected);

    viewer.ToolTap(0, u"đường");
    viewer.ToolTap(0, u"👍");
    viewer.ToolTap(0, u"ệ");  // Dạng tổ hợp dấu rời.
    viewer.Expect(name + "long text", {Text("đường"), Text("👍"), Text("ệ")});

    // Chuỗi trùng chữ in trên phím thì sự kiện chỉ là một lần bấm phím bình thường.
    viewer.ToolTap(kVK_ANSI_A, u"a");
    viewer.ToolTap(kVK_ANSI_A, u"a", kShift);
    viewer.Expect(name + "posted key", text_mode
        ? std::vector<Sent>{Text("a"), Text("A")}
        : std::vector<Sent>{Down('A'), Up('A'), Down(kVkLeftShift), Down('A'), Up('A'), Up(kVkLeftShift)});
    viewer.ToolTap(kVK_ANSI_A, u"A");
    viewer.Expect(name + "upper case without Shift", {Text("A")});

    // Công cụ dán bằng Cmd+V và phím điều hướng vẫn là phím.
    viewer.ToolTap(kVK_ANSI_V, {}, kCommand);
    viewer.ToolTap(kVK_LeftArrow);
    viewer.Expect(name + "posted shortcut", {Down(kVkLeftCommand), Down('V'), Up('V'), Up(kVkLeftCommand),
                                             Down(0x25), Up(0x25)});

    // Đang giữ Shift: không phím bổ trợ nào bị nhả hay nhấn thêm vì chữ của bộ gõ.
    viewer.Modifier(kVK_Shift, kShift);
    viewer.ToolTap(0, u"Ệ", kShift);
    viewer.Modifier(kVK_Shift, 0);
    viewer.Expect(name + "Shift held", {Down(kVkLeftShift), Text("Ệ"), Up(kVkLeftShift)});
  }
}

void TestHeldKey() {
  Viewer viewer(KeyboardLayoutMode::Physical);
  viewer.Key(kVK_ANSI_A, true);
  viewer.Tool(kVK_ANSI_A, true, u"ầ");
  viewer.Key(kVK_ANSI_A, false);
  viewer.Expect("tool text on a key the user holds", {Down('A'), Text("ầ"), Up('A')});
}

// Phím thật không bao giờ bị coi là chữ của công cụ, dù chuỗi của nó khác chữ in trên phím.
void TestHardwareKey() {
  Viewer viewer(KeyboardLayoutMode::Physical, "com.apple.keylayout.French-PC");
  CGEventRef event = CGEventCreateKeyboardEvent(nullptr, kVK_ANSI_Q, true);
  const UniChar other[] = {u'ệ'};
  CGEventKeyboardSetUnicodeString(event, 1, other);
  CGEventSetIntegerValueField(event, kCGEventSourceUnixProcessID, 0);
  const bool is_tool = !crossdesk::MacToolText(event, kVK_ANSI_Q, nullptr).empty();
  CGEventSetIntegerValueField(event, kCGEventSourceUnixProcessID, getpid());
  const bool tool_seen = !crossdesk::MacToolText(event, kVK_ANSI_Q, nullptr).empty();
  CFRelease(event);
  if (is_tool || !tool_seen) {
    std::cout << "FAIL the sender of an event decides whether its string is typed text\n";
    ++failures;
  }
}

void TestCapsLock() {
  Viewer viewer(KeyboardLayoutMode::Text);
  viewer.Modifier(kVK_CapsLock, kCGEventFlagMaskAlphaShift);
  viewer.Tap(kVK_ANSI_A, kCGEventFlagMaskAlphaShift);
  viewer.Tap(kVK_ANSI_1, kCGEventFlagMaskAlphaShift);
  viewer.Tap(kVK_ANSI_1, kCGEventFlagMaskAlphaShift | kShift);
  viewer.Modifier(kVK_CapsLock, 0);
  viewer.Tap(kVK_ANSI_A);
  viewer.Expect("Caps Lock in text mode", {Down(0x14), Up(0x14), Text("A"), Text("1"), Text("!"), Down(0x14),
                                            Up(0x14), Text("a")});
}

void TestDeadKeys() {
  Viewer viewer(KeyboardLayoutMode::Text, "com.apple.keylayout.Spanish-ISO");
  viewer.Tap(kVK_ANSI_Quote);  // Phím chết ´.
  viewer.Tap(kVK_ANSI_E);
  viewer.Tap(kVK_ANSI_E);
  viewer.Expect("dead key", {Text("é"), Text("e")});
  viewer.Tap(kVK_ANSI_Quote);
  viewer.ToolTap(0, u"ộ");
  viewer.Tap(kVK_ANSI_E);
  viewer.Expect("tool text after a dead key", {Text("ộ"), Text("e")});
}

// Gõ ngẫu nhiên lẫn chữ của bộ gõ: chữ ra đúng thứ tự, mỗi phím nhấn được nhả đúng một lần.
void TestRandomTyping(unsigned seeds) {
  const std::u16string letters[] = {u"ă", u"ệ", u"ư", u"ơn", u"Đ", u"ỹ"};
  const std::string letters_utf8[] = {"ă", "ệ", "ư", "ơn", "Đ", "ỹ"};
  const CGKeyCode keys[] = {kVK_ANSI_A, kVK_ANSI_S, kVK_ANSI_D, kVK_ANSI_W, kVK_Delete, kVK_LeftArrow};
  for (unsigned seed = 1; seed <= seeds && !failures; ++seed) {
    std::mt19937 random(seed);
    Viewer viewer(seed % 2 ? KeyboardLayoutMode::Physical : KeyboardLayoutMode::Text);
    std::map<CGKeyCode, bool> down;
    bool shift = false;
    std::vector<std::string> typed;
    const auto flags = [&] { return shift ? kShift : CGEventFlags{0}; };
    const auto toggle = [&](CGKeyCode key) {
      down[key] = !down[key];
      viewer.Key(key, down[key], flags());
    };
    for (int index = 0; index < 80; ++index) {
      const auto action = random() % 8;
      if (action == 0) {
        shift = !shift;
        viewer.Modifier(kVK_Shift, flags());
      } else if (action < 4) {
        const auto letter = random() % std::size(letters);
        const CGKeyCode key = random() % 2 ? 0 : kVK_ANSI_X;
        if (down[key]) continue;
        viewer.ToolTap(key, letters[letter], flags());
        typed.push_back(letters_utf8[letter]);
      } else {
        toggle(keys[random() % std::size(keys)]);
      }
    }
    for (const auto key : keys)
      if (down[key]) toggle(key);
    if (shift) {
      shift = false;
      viewer.Modifier(kVK_Shift, 0);
    }
    std::map<int, int> held;
    std::vector<std::string> texts;
    for (const auto& event : viewer.sent()) {
      if (event.key) held[event.key] = event.down;
      else if (static_cast<unsigned char>(event.text[0]) >= 0x80) texts.push_back(event.text);
    }
    bool stuck = false;
    for (const auto& [key, still_down] : held) stuck |= still_down != 0;
    if (stuck || texts != typed || viewer.leaked()) {
      std::cout << "FAIL seed " << seed << ": " << (stuck ? "a key stays pressed" : "typed text differs") << ":"
                << Describe(viewer.sent()) << '\n';
      ++failures;
    }
  }
}

}  // namespace

int main() {
  TestToolText();
  TestHeldKey();
  TestHardwareKey();
  TestCapsLock();
  TestDeadKeys();
  TestRandomTyping(std::getenv("CROSSDESK_VERIFY_LONG") ? 5000 : 200);
  if (failures) return 1;
  std::cout << "macos_typed_text_test passed\n";
  return 0;
}
