"""Kịch bản chứng minh đỏ của lớp 20 (input sang máy kia sai hoặc mất) và lớp 23 (phím này thành phím khác).

Khung nhị phân là tính năng mới nên không có commit hỏng để lấy mã cũ: mỗi đột biến gỡ đúng một chốt mà
cổng phải bắt. prove_regressions.py chạy trên Mac nên lớp 23 chỉ có kịch bản cho `macos-key-events`;
`windows-key-injection` được chứng minh đỏ bằng tay trên Windows, kết quả ghi trong PR.
"""

APP = "apps/desktop/src"
FRAME = "libs/wire/include/input_frame.h"
REMOTE_ACTION = "libs/wire/src/remote_action.cpp"
GUI_RUNTIME = f"{APP}/gui/runtime/gui_runtime.cpp"
PEER_EVENTS = f"{APP}/gui/runtime/peer_event_handler.cpp"
PEER_DATA = f"{APP}/gui/runtime/peer_data_callbacks.cpp"
SMOKE = "scripts/verify/release_smoke.py"
MAC_KEYBOARD = f"{APP}/platform/macos/input/keyboard/keyboard_capturer.cpp"
MAC_KEY_EVENT = f"{APP}/platform/macos/input/keyboard/macos_key_event.h"
MAC_KEY_POSITION = f"{APP}/platform/macos/input/keyboard/macos_key_position.h"
MAC_TYPING_KEYS = f"{APP}/platform/common/input/mac_typing_keys.h"
KEY_CONVERTER = f"{APP}/device_controller/keyboard_converter.h"
KEYBOARD_CONTROLLER = f"{APP}/gui/features/input/keyboard_controller.cpp"
IOS_PHYSICAL = "apps/ios/CrossDeskMobile/Input/RemotePhysicalKeyboard.swift"
IOS_SYSTEM = "apps/ios/CrossDeskMobile/Input/RemoteSystemKeyboard.swift"
# Khối của upstream v1.7.13 trong CheckRemoteTimeouts mà fork đã bỏ (PR 61, Devin).
UPSTREAM_MODIFIER_EXPIRY = """#ifdef __APPLE__
    state.last_seen_tick = now;
    for (auto held = state.pressed_keys.begin(); held != state.pressed_keys.end();) {
      const auto& key = held->second;
      if (IsKeyboardModifier(key.key_code) &&
          ApplyRemoteKey(it->first, state, {key.key_code, false, key.scan_code, key.extended}))
        held = state.pressed_keys.erase(held);
      else
        ++held;
    }
#endif
    ++it;
  }
"""


def replace(path, old, new):
    return ("replace", path, old, new)


FRAME_SCENARIOS = [
    ("input-frames", 20, "frames sent to a host that never advertised them",
     [replace(FRAME, "    if (peer_version >= 1) {\n", "    if (true) {\n")], None),
    ("input-frames", 20, "a capability of the wrong type that drops the whole host information",
     [replace(REMOTE_ACTION, "input_frames != host_info_object.end() && input_frames->is_number_unsigned() &&\n",
              "input_frames != host_info_object.end() &&\n")], None),
    ("input-frames", 20, "an action the frame cannot carry is dropped instead of sent as JSON",
     [replace(FRAME, "      if (!frame_->empty()) return *frame_;\n", "      return *frame_;\n")], None),
    ("input-frames", 20, "a pointer frame longer than its fixed size is accepted",
     [replace(FRAME, "bytes[1] == kPointerKind && size == kPointerSize", "bytes[1] == kPointerKind && size >= kPointerSize")],
     None),
    ("input-frames", 20, "a key state that is neither down nor up is accepted",
     [replace(FRAME, "  if (bytes[2] > KeyFlag::key_up || bytes[3] > 1) return false;\n",
              "  if (bytes[3] > 1) return false;\n")], None),
    ("input-frames", 20, "a position that is not a finite number reaches the host",
     [replace(FRAME, "  if (!std::isfinite(first) || !std::isfinite(second)) return false;\n", "")], None),
    ("input-frames", 20, "a frame carries more wheel steps than the JSON form allows (upstream v1.7.13-3)",
     [replace(FRAME, "  if (!ValidWheelSteps(steps)) return false;\n", "")], None),
    ("input-frames", 20, "a display the host cannot have is accepted",
     [replace(FRAME, "  if (display != kHostDisplay && (relative || display >= kMaxResolutionDisplays)) return false;\n",
              "")], None),
    ("input-frames", 20, "numbers in the byte order of the sender instead of little-endian",
     [replace(FRAME, "static_cast<unsigned char>(value >> (8 * i))",
              "static_cast<unsigned char>(value >> (8 * (sizeof(T) - 1 - i)))")], None),
    ("input-frames", 20, "the extended bit of a key is lost (right Ctrl becomes left Ctrl)",
     [replace(FRAME, "  frame[3] = key.extended ? 1 : 0;\n", "")], None),
    ("input-frames", 20, "the order number of a pointer event is lost",
     [replace(FRAME, "  Put(frame, 20, action.pointer_sequence);\n", "")], None),
    ("input-frames", 20, "a relative move read as a position",
     [replace(FRAME, "  if (relative && flag == MouseFlag::move) {\n", "  if (false) {\n")], None),
]

WIRING_SCENARIOS = [
    ("input-frame-wiring", 20, "the Windows frontend advertises frames for a service that may be older",
     [replace(PEER_EVENTS, '  if (!managed_host_frontend_ || id.rfind("lan/", 0) == 0)\n'
              '    information["host_info"]["input_frame_version"]',
              '    information["host_info"]["input_frame_version"]')], None),
    ("input-frame-wiring", 20, "a new session starts with the version of the host before it",
     [replace(PEER_EVENTS, "          props->input_frame_version_ = 0;\n", "")], None),
    ("input-frame-wiring", 20, "the controller never learns the version of its host",
     [replace(PEER_DATA, "        props->input_frame_version_ = remote_action.i.input_frame_version;\n", "")], None),
    ("input-frame-wiring", 20, "the host reads every packet as JSON",
     [replace(PEER_DATA, "  if (is_input_frame ? !input_frame::Decode(data, size, remote_action)\n"
              "                     : !remote_action.from_json(json_str)) {\n",
              "  if (!remote_action.from_json(json_str)) {\n")], None),
    ("input-frame-wiring", 20, "every host gets a frame, whatever it advertised",
     [replace(GUI_RUNTIME, "payload.For(props->input_frame_version_)", "payload.For(input_frame::kVersion)")], None),
    ("input-frame-wiring", 20, "a frame inside the JSON control stream of an older host",
     [replace(GUI_RUNTIME, "legacy.Send(props->peer_, payload.Json(), text,",
              "legacy.Send(props->peer_, payload.For(1), text,")], None),
    ("input-frame-wiring", 20, "clicks and relative moves on the channel that may lose them",
     [replace(GUI_RUNTIME, "    const int result = mouse_move && !action.m.relative\n", "    const int result = mouse\n")],
     None),
    ("remote-key-expiry", 20, "a Mac host releases Shift held by MCP key_down after 2.5 s (upstream v1.7.13-1 merge)",
     [replace(KEYBOARD_CONTROLLER, "    const auto& state = it->second;\n    if (state.pressed_keys.empty()",
              "    auto& state = it->second;\n    if (state.pressed_keys.empty()"),
      replace(KEYBOARD_CONTROLLER, "    ++it;\n  }\n}\n\n}  // namespace crossdesk",
              UPSTREAM_MODIFIER_EXPIRY + "}\n\n}  // namespace crossdesk")],
     None),
    ("remote-key-expiry", 20, "keys of a peer that never sent keyboard_state expire like those of a peer that did",
     [replace(KEYBOARD_CONTROLLER, "    if (state.keyboard_state_seen) {\n      const auto expired = it++;",
              "    if (true) {\n      const auto expired = it++;")], None),
]

SMOKE_SCENARIOS = [
    ("py/scripts/verify", "-", "release smoke that passes when the same build still sends JSON",
     [replace(SMOKE, 'controller.get("input_frame_version") == 0', "False")], None),
    ("py/scripts/verify", "-", "release smoke that runs one build twice although a second one was given",
     [replace(SMOKE, 'host_binary if role == "host" and host_binary else binary', "binary")], None),
]

# Bàn phím phần cứng của iOS tới host Windows (PR 61, Devin); fork không phát hành iOS nên chỉ có test trên mã nguồn.
IOS_SCENARIOS = [
    ("py/scripts/verify", "-", "an iOS hardware key forwarded although a US host types another character",
     [replace(IOS_PHYSICAL, "        return characters == (modifiers.contains(.shift) ? shifted : plain)\n",
              "        return true\n")], None),
    ("py/scripts/verify", "-", "iOS hardware letters compared without Caps Lock and Shift folded",
     [replace(IOS_PHYSICAL, "return characters.lowercased() == plain }", "return characters == plain }")], None),
    ("py/scripts/verify", "-", "the iOS system keyboard forwards every hardware key to a Windows host (upstream v1.7.13)",
     [replace(IOS_SYSTEM, "            if !shortcut && !plainDelete && !mapped,\n",
              "            if false,\n")], None),
    ("py/scripts/verify", "-", "an iOS hardware key sent as text to a host that only accepts keys drops `é`",
     [replace(IOS_PHYSICAL, "        hostAcceptsText && !reproducesLocalCharacter(", "        !reproducesLocalCharacter(")],
     None),
    ("py/scripts/verify", "-", "ASCII from an iOS hardware key retyped with US keys on a key-only host (AZERTY `&` "
     "becomes `7`, held Shift released)",
     [replace(IOS_PHYSICAL, "        hostAcceptsText && !reproducesLocalCharacter(",
              "        (hostAcceptsText || characters.unicodeScalars.allSatisfy { $0.isASCII })\n"
              "            && !reproducesLocalCharacter(")], None),
    ("py/scripts/verify", "-", "the iOS system keyboard never learns that the host accepts text",
     [replace(IOS_SYSTEM, "        controller.editor.hostAcceptsText = hostAcceptsText\n", "")], None),
]

KEY_SCENARIOS = [
    ("macos-key-events", 23, "function, navigation and keypad keys without the flags macOS shortcuts match",
     [replace(MAC_KEY_EVENT, "held | MacKeyClassFlags(key)", "held")], None),
    ("macos-key-events", 23, "Ctrl+arrow without the fn flag (Spaces do not switch)",
     [replace(MAC_KEY_EVENT, "    kCGEventFlagMaskNumericPad | kCGEventFlagMaskSecondaryFn | kCGEventFlagMaskHelp;",
              "    kCGEventFlagMaskNumericPad | kCGEventFlagMaskHelp;")], None),
    ("macos-key-events", 23, "a held modifier that is missing from the next key",
     [replace(MAC_KEY_EVENT, "held | MacKeyClassFlags(key)", "MacKeyClassFlags(key)")], None),
    # PostKeyboardEvent của upstream gắn lại dấu trước khi gửi, nên phải gỡ cả hai chỗ mới thành phím thật.
    ("macos-key-events", 23, "an injected key the capture code cannot tell from a real one",
     [replace(MAC_KEY_EVENT, "  CGEventSetIntegerValueField(event, kCGEventSourceUserData, kCrossDeskInjectedEvent);\n",
              ""),
      replace(MAC_KEYBOARD, "  CGEventSetIntegerValueField(event, kCGEventSourceUserData, kCrossDeskInjectedEvent);\n"
              "  CGEventPost(kCGHIDEventTap, event);\n", "  CGEventPost(kCGHIDEventTap, event);\n")], None),
    ("macos-key-events", 23, "a key of a French or German layout sent by its US name only",
     [replace(MAC_KEY_POSITION, "character != static_cast<UniChar>(typing.us_character) ? typing.scan_code : 0",
              "character != static_cast<UniChar>(typing.us_character) ? 0 : 0")], None),
    ("macos-key-events", 23, "a US layout viewer that starts to send key positions",
     [replace(MAC_KEY_POSITION, "character && character != static_cast<UniChar>(typing.us_character)", "character")],
     None),
    ("macos-key-events", 23, "the two swapped keys of an ISO keyboard sent unswapped",
     [replace(MAC_KEY_POSITION, "  if (key == kMacGraveKey && angle_bracket_on_grave_key) return kPcIsoScanCode;\n", "")],
     None),
    ("macos-key-events", 23, "two letters swapped in the key position table",
     [replace(MAC_TYPING_KEYS, "{0x2C, 'z'}", "{0x15, 'z'}")], None),
    ("macos-key-events", 23, "the Mission Control key is dropped by the viewer",
     [replace(KEY_CONVERTER, "    {0xA0, kVkMacMissionControl},\n", "    {0xA0, 0},\n")], None),
    ("macos-key-events", 23, "the Mission Control key left to the viewer's own desktop without a Windows relay "
     "(upstream v1.7.11-2 merge)",
     [replace(MAC_KEYBOARD,
              "      if (keyboard_capturer->CaptureSystemKey(key_code, action, event, is_key_down))\n"
              "        return nullptr;\n",
              "      return keyboard_capturer->CaptureSystemKey(key_code, action, event, is_key_down)\n"
              "                 ? nullptr : event;\n")], None),
    ("macos-key-events", 23, "the release of a Mission Control key forwarded as a key swallowed by the system path",
     [replace(MAC_KEYBOARD, "  if (held != presses_.end() && held->second.key.key_code) return false;\n", "")], None),
    ("macos-key-events", 23, "F17 injected as another key",
     [replace(KEY_CONVERTER, "    {0x80, 0x40},  // F17\n", "    {0x80, 0x4F},  // F17\n")], None),
]

SCENARIOS = KEY_SCENARIOS + FRAME_SCENARIOS + WIRING_SCENARIOS + SMOKE_SCENARIOS + IOS_SCENARIOS
