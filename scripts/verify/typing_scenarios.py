"""Kịch bản chứng minh đỏ của lớp 24 (chữ có dấu tới máy kia thành chữ khác, mất, nhân đôi hoặc kẹt phím).

Mỗi đột biến gỡ đúng một chốt mà cổng phải bắt. prove_regressions.py chạy trên Mac, nên `linux-x11-typing` và chặng
Windows của `windows-key-injection` được chứng minh đỏ bằng tay trên WSL và Windows, kết quả ghi trong PR. Nhánh phím
packet của host nằm trong app, chỉ release-smoke chạm tới: cách chứng minh đỏ nằm ở docs/VERIFY.md.
"""

APP = "apps/desktop/src"
PACKET_TEXT = f"{APP}/platform/common/input/packet_key_text.h"
KEYBOARD_STATE = f"{APP}/platform/common/input/keyboard_state.h"
TEXT_ROUTE = f"{APP}/gui/features/input/typed_text_route.h"
MAC_KEYBOARD = f"{APP}/platform/macos/input/keyboard/keyboard_capturer.cpp"
MAC_TYPED_TEXT = f"{APP}/platform/macos/input/keyboard/macos_typed_text.h"
SMOKE_TYPING = f"{APP}/gui/runtime/test_release_smoke_typing.h"
DISPATCHER = f"{APP}/gui/features/input/remote_input_dispatcher.cpp"
CHECKER = "scripts/verify/vietnamese_typing.py"
SMOKE = "scripts/verify/release_smoke.py"
PEER_EVENTS = f"{APP}/gui/runtime/peer_event_handler.cpp"
PEER_DATA = f"{APP}/gui/runtime/peer_data_callbacks.cpp"
REMOTE_ACTION = "libs/wire/src/remote_action.cpp"
KEY_MAPPER = "libs/wire/include/keyboard_mapper.h"
WINDOWS_ONLY = "return platform == HostPlatform::Windows ? TypedTextRoute::kPacketKeys : TypedTextRoute::kNone;"


def replace(path, old, new):
    return ("replace", path, old, new)


PACKET_SCENARIOS = [
    ("packet-key-text", 24, "an emoji typed as two broken halves",
     [replace(PACKET_TEXT, "      high_ = unit;\n", "")], None),
    ("packet-key-text", 24, "a lone half of a surrogate pair typed as broken text",
     [replace(PACKET_TEXT, "      if (!high) return {};\n", "")], None),
    ("packet-key-text", 24, "a Windows line end typed as two Returns",
     [replace(PACKET_TEXT, "unit == '\\n' && after_return", "false")], None),
    ("packet-key-text", 24, "half a sentence sent when its tail is broken UTF-8",
     [replace(PACKET_TEXT, "    if (size == 0 || index + size > text.size()) return {};\n",
              "    if (size == 0 || index + size > text.size()) return units;\n")], None),
    ("packet-key-text", 24, "a packet key counted as held, so a release timeout leaves it to the heartbeat",
     [replace(KEYBOARD_STATE, "  if (key.key_code == kPacketKey) return;\n", "")], None),
    ("packet-key-text", 24, "a heartbeat of an older viewer that types the last character again",
     [replace(KEYBOARD_STATE, "    if (key.key_code == kPacketKey) continue;  // Older peers report it as held.\n",
              "")], None),
    ("packet-key-text", 24, "typed characters sent to an older Linux host, which writes them to its log",
     [replace(TEXT_ROUTE, WINDOWS_ONLY, WINDOWS_ONLY.replace("== HostPlatform::Windows", "!= HostPlatform::MacOS"))],
     None),
    ("packet-key-text", 24, "packet keys sent to an older Mac, which drops them without a word (PR 54 Devin)",
     [replace(TEXT_ROUTE, WINDOWS_ONLY, WINDOWS_ONLY.replace("== HostPlatform::Windows", "!= HostPlatform::Linux"))],
     None),
    ("packet-key-text", 24, "raw packet keys of a Windows viewer held back from a host too old to name its system",
     [replace(TEXT_ROUTE, "return platform == HostPlatform::Unknown ||\n         ", "return ")], None),
    ("packet-key-text", 24, "a packet key that is pressed and never released",
     [replace(TEXT_ROUTE, "{KeyFlag::key_down, KeyFlag::key_up}", "{KeyFlag::key_down}")], None),
    ("packet-key-text", 24, "a Mac with its input method on taken for an older Mac (PR 54 Devin)",
     [replace(PEER_EVENTS, 'if (*key_events && legacy_ime_hint) AskForKeyEvents(info);',
              'if (*key_events && legacy_ime_hint) info["supports_text_input"] = false;')], None),
    ("packet-key-text", 24, "a controller that reads only the capability for layout text",
     [replace(PEER_DATA, "TakesCommittedText(remote_action.i)", "remote_action.i.supports_text_input")], None),
    ("packet-key-text", 24, "a Mac with its input method on sent letters instead of keys",
     [replace(TEXT_ROUTE, '  host_info["supports_text_input"] = false;\n', "")], None),
    ("packet-key-text", 24, "a host that claims composed text although it cannot type it",
     [replace(TEXT_ROUTE, '  if (host_info.value("supports_text_input", false)) host_info', "  host_info")], None),
    ("packet-key-text", 24, "host information dropped over a capability of the wrong type",
     [replace(REMOTE_ACTION, "committed_text->is_boolean() && ", "")], None),
    ("packet-key-text", 24,
     "a packet key held on a Windows host after a heartbeat drops it from the key mapper (upstream v1.7.13-1 merge)",
     [replace(KEY_MAPPER, "    if (input.key_value == kPacketVk) return {{input, down}};\n", "")], None),
]

CAN_CONTINUE = "return !stopping_ && connected_.count(id) && !blocked_.count(id);"
CANCEL_SCENARIOS = [
    ("remote-text-cancel", 24, "a host that types the rest of a text after the controller disconnects",
     [replace(DISPATCHER, CAN_CONTINUE, "return !stopping_ || id.empty();")], None),
    ("remote-text-cancel", 24, "the rest of an old text typed into the next session of the same controller",
     [replace(DISPATCHER, CAN_CONTINUE, "return !stopping_ && connected_.count(id);")], None),
    ("remote-text-cancel", 24, "a text that keeps typing while the app closes",
     [replace(DISPATCHER, CAN_CONTINUE, "return !blocked_.count(id);")], None),
]

MAC_SCENARIOS = [
    ("macos-typed-text", 24, "text of an input tool on the Mac forwarded as the key A",
     [replace(MAC_KEYBOARD, "    if (is_key_down && keyboard_capturer->CaptureToolText(key_code, event)) return nullptr;\n",
              "")], None),
    ("macos-typed-text", 24, "Caps Lock ignored for letters typed as text",
     [replace(MAC_KEYBOARD, "kUCKeyActionDown, MacLayoutModifiers(flags),", "kUCKeyActionDown, (flags >> 16) & 0xff,")],
     None),
    ("macos-typed-text", 24, "a key of the real keyboard taken for text of an input tool",
     [replace(MAC_TYPED_TEXT,
              "  if (!CGEventGetIntegerValueField(event, kCGEventSourceUnixProcessID)) return {};  // Bàn phím thật.\n",
              "")], None),
    ("macos-typed-text", 24, "the key-up of typed text sent as a key release",
     [replace(MAC_KEYBOARD, "    presses_.insert_or_assign(key, KeyPress{{}, CGEventGetTimestamp(event)});\n", "    {}\n")],
     None),
    ("macos-typed-text", 24, "a key the user holds lost when a tool types on the same key code",
     [replace(MAC_KEYBOARD, "  if (held == presses_.end() || !held->second.key.key_code)\n", "")], None),
    ("macos-typed-text", 24, "a pending dead key that changes the letter after typed text",
     [replace(MAC_KEYBOARD, "  if (text.empty()) return false;\n  dead_key_state_ = 0;\n",
              "  if (text.empty()) return false;\n")], None),
    ("macos-typed-text", 24, "Shift+A from a tool that posts the plain letter typed lowercase (upstream v1.7.11-2 merge)",
     [replace(MAC_KEYBOARD,
              "      else if (length == 1 && posted[0] == MacKeyBaseCharacter(key, layout, keyboard_type))\n"
              "        posted.clear();\n", "")], None),
    ("macos-typed-text", 24, "an ordinary posted key turned into text",
     [replace(MAC_TYPED_TEXT, "std::equal(chars, chars + count, printed, printed + printed_count)", "false")], None),
]

SMOKE_SCENARIOS = [
    ("cpp/test_release_smoke_typing_test", 24, "a typing trace that skips the lines it cannot read",
     [replace(SMOKE_TYPING, "    if (!step) return std::nullopt;\n", "    if (!step) continue;\n")], None),
    ("cpp/test_release_smoke_typing_test", 24, "a typing log that loses key releases",
     [replace(SMOKE_TYPING, '(key_down ? " 1 " : " 0 ")', '" 1 "')], None),
    ("py/scripts/verify", "-", "a typing check that ignores the text the host would type",
     [replace(CHECKER, "        if editor.text() != wanted:\n", "        if False:\n"),
      replace(CHECKER, "        if actual != expected:\n", "        if False:\n")], None),
    ("py/scripts/verify", "-", "a typing check that ignores keys left held",
     [replace(CHECKER, "        if editor.held:\n", "        if False:\n")], None),
    ("py/scripts/verify", "-", "a typing check that expects a stray release the controller no longer sends (upstream v1.7.13)",
     [replace(CHECKER, "            if not down and vk not in held:\n", "            if False:\n")], None),
    ("py/scripts/verify", "-", "release smoke that passes when the host wrote no typing log",
     [replace(SMOKE, 'return False, ["typing: the host wrote no typing log"]', "return None, []")],
     None),
]

SCENARIOS = PACKET_SCENARIOS + CANCEL_SCENARIOS + MAC_SCENARIOS + SMOKE_SCENARIOS
