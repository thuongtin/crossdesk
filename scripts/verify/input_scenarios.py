"""Kịch bản chứng minh đỏ của lớp 20 (input sang máy kia sai hoặc mất), nằm riêng cho gọn.

Khung nhị phân là tính năng mới nên không có commit hỏng để lấy mã cũ: mỗi đột biến gỡ đúng một chốt mà
cổng phải bắt.
"""

APP = "apps/desktop/src"
FRAME = "libs/wire/include/input_frame.h"
REMOTE_ACTION = "libs/wire/src/remote_action.cpp"
GUI_RUNTIME = f"{APP}/gui/runtime/gui_runtime.cpp"
PEER_EVENTS = f"{APP}/gui/runtime/peer_event_handler.cpp"
PEER_DATA = f"{APP}/gui/runtime/peer_data_callbacks.cpp"
SMOKE = "scripts/verify/release_smoke.py"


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
]

SMOKE_SCENARIOS = [
    ("py/scripts/verify", "-", "release smoke that passes when the same build still sends JSON",
     [replace(SMOKE, 'controller.get("input_frame_version") == 0', "False")], None),
    ("py/scripts/verify", "-", "release smoke that runs one build twice although a second one was given",
     [replace(SMOKE, 'host_binary if role == "host" and host_binary else binary', "binary")], None),
]

SCENARIOS = FRAME_SCENARIOS + WIRING_SCENARIOS + SMOKE_SCENARIOS
