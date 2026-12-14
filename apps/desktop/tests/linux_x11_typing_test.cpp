// Test cho cổng linux-x11-typing: gõ chữ có dấu bằng chính code tiêm của host X11 vào một cửa sổ trên Xvfb riêng,
// rồi đọc lại những gì cửa sổ đó nhận được. Không bao giờ chạy trên màn hình đang có người dùng: chỉ nhận đúng
// Xvfb mà cổng vừa mở (CROSSDESK_TEST_XVFB) và từ chối nếu trên đó đã có cửa sổ nào.
#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <poll.h>
#include <xkbcommon/xkbcommon.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <thread>
#include <utility>

#define _RD_LOG_H_
#define LOG_INFO(...) ((void)0)
#define LOG_WARN(...) ((void)0)
#define LOG_ERROR(...) ((void)0)
#include "keyboard/keyboard_capturer.cpp"
#include "keyboard/keyboard_capturer_wayland.cpp"
#include "keyboard/keyboard_text.cpp"
#include "keyboard/wayland_text_keyboard.cpp"

// Test chỉ chạy trên Xvfb, nên đường Wayland của host không bao giờ được dùng tới.
bool crossdesk::IsWaylandSession() { return false; }

namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr int kReturn = 0x0D;
constexpr int kBack = 0x08;
constexpr int kShift = 0xA0;

int failures = 0;

void Expect(bool condition, const std::string& message) {
  if (condition) return;
  if (++failures <= 20) std::printf("FAIL %s\n", message.c_str());
}

bool PrivateDisplay() {
  const char* expected = std::getenv("CROSSDESK_TEST_XVFB");
  const char* actual = std::getenv("DISPLAY");
  if (!expected || !actual || std::string(expected) != actual || std::getenv("WAYLAND_DISPLAY")) return false;
  Display* display = XOpenDisplay(nullptr);
  if (!display) return false;
  Window root, parent, *children = nullptr;
  unsigned count = 1;
  const bool read = XQueryTree(display, DefaultRootWindow(display), &root, &parent, &children, &count) != 0;
  if (children) XFree(children);
  XCloseDisplay(display);
  return read && count == 0;
}

// Một ô nhập chữ tối giản: đọc phím như ứng dụng X11 thường làm (bảng phím hiện tại, Shift, Caps Lock).
class Editor {
 public:
  Editor() : display_(XOpenDisplay(nullptr)) {
    window_ = XCreateSimpleWindow(display_, DefaultRootWindow(display_), 0, 0, 320, 120, 0, 0, 0);
    XSelectInput(display_, window_, KeyPressMask | KeyReleaseMask | StructureNotifyMask | FocusChangeMask);
    XMapWindow(display_, window_);
    for (XEvent event; XNextEvent(display_, &event), event.type != MapNotify;) {}
    XSetInputFocus(display_, window_, RevertToParent, CurrentTime);
    for (XEvent event; XNextEvent(display_, &event), event.type != FocusIn;) {}
    // Xlib chỉ nạp bảng phím khi tra phím đầu tiên, và bỏ sót thay đổi nào đến đúng lúc đang nạp. Ứng dụng
    // thật đã qua bước này từ lâu, nên nạp luôn ở đây.
    XKeyEvent first{};
    first.display = display_;
    first.keycode = XKeysymToKeycode(display_, XK_a);
    char bytes[16];
    XLookupString(&first, bytes, sizeof(bytes), nullptr, nullptr);
  }
  ~Editor() { XCloseDisplay(display_); }

  // Đọc tới khi bên gõ xong (`typing`) và không còn sự kiện nào nữa, rồi trả về và xoá nội dung ô.
  std::string Take(const std::atomic<bool>* typing = nullptr) {
    auto last = Clock::now();
    while ((typing && *typing) || Clock::now() - last < milliseconds(150)) {
      if (!XPending(display_)) {
        pollfd waiter{ConnectionNumber(display_), POLLIN, 0};
        poll(&waiter, 1, 10);
        continue;
      }
      XEvent event;
      XNextEvent(display_, &event);
      last = Clock::now();
      Handle(event);
    }
    return std::exchange(text_, {});
  }
  const std::set<unsigned>& Held() const { return held_; }

 private:
  void Handle(XEvent& event) {
    if (event.type == MappingNotify) {
      XRefreshKeyboardMapping(&event.xmapping);
    } else if (event.type == KeyRelease) {
      held_.erase(event.xkey.keycode);
    } else if (event.type == KeyPress) {
      held_.insert(event.xkey.keycode);
      char bytes[16];
      KeySym symbol = NoSymbol;
      XLookupString(&event.xkey, bytes, sizeof(bytes), &symbol, nullptr);
      // GTK tự viết hoa khi Caps Lock bật mà phím mang cùng một ký tự ở cả hai mức; Xlib thì không.
      if ((event.xkey.state & LockMask) && symbol == XkbKeycodeToKeysym(display_, event.xkey.keycode, 0, 0) &&
          symbol == XkbKeycodeToKeysym(display_, event.xkey.keycode, 0, 1)) {
        symbol = xkb_keysym_to_upper(static_cast<xkb_keysym_t>(symbol));
      }
      if (symbol == XK_BackSpace) {
        while (!text_.empty() && (text_.back() & 0xC0) == 0x80) text_.pop_back();
        if (!text_.empty()) text_.pop_back();
      } else if (symbol == XK_Return) {
        text_ += '\n';
      } else if (symbol == XK_Tab) {
        text_ += '\t';
      } else if (!IsModifierKey(symbol)) {
        char utf8[8]{};
        if (xkb_keysym_to_utf8(static_cast<xkb_keysym_t>(symbol), utf8, sizeof(utf8)) > 1) text_ += utf8;
      }
    }
  }

  Display* display_;
  Window window_ = 0;
  std::string text_;
  std::set<unsigned> held_;
};

// Số phím chưa gán ký tự nào: host mượn chúng để gõ chữ có dấu và phải trả lại hết khi phiên đóng.
int FreeKeycodes() {
  Display* display = XOpenDisplay(nullptr);
  int low, high, width, free_codes = 0;
  XDisplayKeycodes(display, &low, &high);
  KeySym* rows = XGetKeyboardMapping(display, low, high - low + 1, &width);
  for (int row = 0; row <= high - low; ++row) {
    bool empty = true;
    for (int level = 0; level < width; ++level) empty &= rows[row * width + level] == NoSymbol;
    free_codes += empty;
  }
  XFree(rows);
  XCloseDisplay(display);
  return free_codes;
}

struct Host {
  crossdesk::PlatformKeyboardCapturer keyboard;

  void Key(int code, bool down) {
    Expect(keyboard.SendKeyboardCommand(code, down, 0, false) == 0, "the host must accept a key");
  }
  void Tap(int code) {
    Key(code, true);
    Key(code, false);
  }
};

// Gõ trong khi ô nhập vẫn đang đọc, như một ứng dụng thật: host được mượn lại một phím ngay khi ô đọc xong nó.
std::string Type(Host& host, Editor& editor, const std::string& text, int& result,
                 const crossdesk::TextInputContext& context = {}) {
  std::atomic<bool> typing{true};
  std::thread sender([&] {
    result = host.keyboard.SendTextCommand(text, context);
    typing = false;
  });
  auto typed = editor.Take(&typing);
  sender.join();
  return typed;
}

void ExpectTyped(Host& host, Editor& editor, const std::string& text, const std::string& what) {
  int result = -1;
  const auto typed = Type(host, editor, text, result);
  Expect(result == 0, what + ": the host must accept the text");
  Expect(typed == text, what + ": wanted \"" + text + "\", got \"" + typed + "\"");
  Expect(editor.Held().empty(), what + ": no key may stay held");
}

// Mọi chữ có dấu của tiếng Việt, mỗi chữ một lần: nhiều hơn số phím trống của bàn phím X11.
const std::string kLower =
    "áàảãạăắằẳẵặâấầẩẫậéèẻẽẹêếềểễệíìỉĩịóòỏõọôốồổỗộơớờởỡợúùủũụưứừửữựýỳỷỹỵđ";
const std::string kUpper =
    "ÁÀẢÃẠĂẮẰẲẴẶÂẤẦẨẪẬÉÈẺẼẸÊẾỀỂỄỆÍÌỈĨỊÓÒỎÕỌÔỐỒỔỖỘƠỚỜỞỠỢÚÙỦŨỤƯỨỪỬỮỰÝỲỶỸỴĐ";

void TypeEverything() {
  Host host;
  Expect(host.keyboard.SupportsTextInput(), "an X11 host must take text");
  Editor editor;

  ExpectTyped(host, editor, "Chiều nay trời đổ mưa, chợ vẫn đông.", "a sentence");
  ExpectTyped(host, editor, "Hết giờ rồi!\nMai gặp\tlại nhé.", "line and tab");
  ExpectTyped(host, editor, kLower, "every lower case letter");
  ExpectTyped(host, editor, kUpper, "every upper case letter");
  ExpectTyped(host, editor, kLower + kUpper + kLower, "every letter twice");

  // Công cụ gõ xoá rồi gõ lại nguyên âm mỗi khi đổi dấu.
  for (int round = 0; round < 40; ++round) {
    host.keyboard.SendTextCommand("e");
    for (const char* retyped : {"ê", "ế", "ề", "ể", "ễ", "ệ"}) {
      host.Tap(kBack);
      host.keyboard.SendTextCommand(retyped);
    }
  }
  std::string expected;
  for (int round = 0; round < 40; ++round) expected += "ệ";
  Expect(editor.Take() == expected, "erase and retype must leave one letter each");

  // Caps Lock của máy host không được đổi chữ mà người dùng đã gõ xong ở máy kia.
  Display* display = XOpenDisplay(nullptr);
  XkbLockModifiers(display, XkbUseCoreKbd, LockMask, LockMask);
  XSync(display, False);
  ExpectTyped(host, editor, "đường Về Nhà", "host Caps Lock is on");
  XkbStateRec state{};
  XkbGetState(display, XkbUseCoreKbd, &state);
  Expect((state.locked_mods & LockMask) != 0, "Caps Lock of the host must stay as it was");
  XkbLockModifiers(display, XkbUseCoreKbd, LockMask, 0);
  XSync(display, False);
  XCloseDisplay(display);

  host.Key(kShift, true);
  host.keyboard.SendTextCommand("Ấm áp");
  host.Key(kShift, false);
  Expect(editor.Take() == "Ấm áp", "a held Shift must not change the text");
  host.Tap(kReturn);
  Expect(editor.Take() == "\n" && editor.Held().empty(), "keys must still work after text");

}

// `count` chữ đầu của một chuỗi UTF-8.
std::string FirstLetters(const std::string& text, int count) {
  size_t end = 0;
  while (end < text.size() && count-- > 0) {
    do ++end;
    while (end < text.size() && (text[end] & 0xc0) == 0x80);
  }
  return text.substr(0, end);
}

// Bên điều khiển ngắt khi host đã hỏi phiên `allowed` lần: chữ sau đó không được hiện ra nữa. Host hỏi một lần
// trước mỗi chữ và một lần ở mỗi nhịp chờ phím trống.
void ExpectStopped(int allowed, int letters, const std::string& what) {
  Host host;
  Editor editor;
  int asked = 0, result = 0;
  crossdesk::TextInputContext closing;
  closing.can_continue = [&] { return ++asked <= allowed; };
  const auto cut = Type(host, editor, kLower + kUpper, result, closing);
  const auto wanted = FirstLetters(kLower + kUpper, letters);
  Expect(result != 0 && asked == allowed + 1, what + ": the host must stop at once");
  Expect(cut == wanted, what + ": wanted \"" + wanted + "\", got \"" + cut + "\"");
  Expect(editor.Held().empty(), what + ": no key may stay held");
}

}  // namespace

int main() {
  if (!PrivateDisplay()) {
    std::printf("FAIL refusing to type: DISPLAY is not the empty Xvfb of this test\n");
    return 2;
  }
  const int before = FreeKeycodes();
  Expect(before > 0, "the test keyboard needs free keys");
  TypeEverything();
  ExpectStopped(0, 0, "a session closed before the first letter");
  ExpectStopped(5, 5, "a session closed while the host types");
  // Mượn hết phím trống rồi thì chữ kế tiếp phải chờ: phiên đóng ngay ở nhịp chờ đầu tiên.
  ExpectStopped(before + 1, before, "a session closed while the host waits for a free key");
  Expect(FreeKeycodes() == before, "every borrowed key must be given back");

  if (failures) {
    std::printf("FAIL %d typing checks\n", failures);
    return 1;
  }
  std::printf("linux_x11_typing_test passed\n");
  return 0;
}
