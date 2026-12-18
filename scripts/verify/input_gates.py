"""Cổng lớp 20 và 23: input gửi sang máy kia sai nghĩa, hoặc máy bản cũ không còn nhận được input.

Lớp 20, khung nhị phân.

Chuột và phím đi bằng khung nhị phân cỡ cố định (`libs/wire/include/input_frame.h`) khi host quảng bá
`input_frame_version`, còn lại vẫn là JSON như trước. Hỏng ở đây không có thông báo nào: người dùng chỉ thấy
chuột đứng im hoặc phím không ăn, và chỉ khi nối với một máy chạy phiên bản khác.

`input-frames` biên dịch và chạy test thật của bộ mã hoá: mỗi seed so từng trường của khung với bản JSON
của cùng sự kiện, đưa khung cụt, khung thừa, khung lật byte và byte ngẫu nhiên vào bộ giải mã, rồi đòi host
không quảng bá (hoặc quảng bá giá trị hỏng) nhận đúng từng byte JSON cũ.

`input-frame-wiring` giữ phần nối dây mà test trên không chạm tới: tiến trình nào được quảng bá, kênh nào
chở loại sự kiện nào, và đường JSON cũ không bao giờ chở khung. Hành vi trong app thật do release-smoke kiểm.

`remote-key-expiry` (tĩnh) giữ việc host chỉ tự nhả phím của peer có gửi `keyboard_state`. Peer chỉ gửi cạnh phím
(lệnh key_down của MCP, bộ điều khiển bản cũ) được giữ Shift hay Cmd bao lâu cũng được; upstream v1.7.13 nhả phím
bổ trợ của nó trên host Mac sau 2,5 s, nên Shift+click thành click (PR 61, Devin).

Lớp 23, phím bấm ở máy này thành phím khác ở máy kia. `macos-key-events` và `windows-key-injection` biên dịch mã
bắt phím và tiêm phím thật của từng hệ điều hành rồi đọc lại sự kiện nó dựng ra. Máy chạy cổng là máy đang có người
dùng, nên không sự kiện nào được gửi: mọi lời gọi gửi phím trong test phải bị thay bằng bản ghi lại, và cổng kiểm
điều đó trên mã nguồn trước khi chạy.

Module được `regression_gates.py` nhập ở cuối tệp để cổng đăng ký vào GATES.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import regression_gates as gates
from regression_gates import Skip, gate

FRAME_TEST = "libs/wire/tests/input_frame_test.cpp"
FRAME_MARKER = "input_frame_test passed"
RUNTIME = "apps/desktop/src/gui/runtime"
GUI_RUNTIME = f"{RUNTIME}/gui_runtime.cpp"
PEER_EVENTS = f"{RUNTIME}/peer_event_handler.cpp"
PEER_DATA = f"{RUNTIME}/peer_data_callbacks.cpp"
SEND = "void GuiRuntime::SendRemoteInput("
RECEIVE = "void PeerEventHandler::OnReceiveDataBuffer("
ADVERTISE = "void GuiRuntime::SendHostInformation("
ADVERTISED = 'information["host_info"]["input_frame_version"]'
KEYBOARD_CONTROLLER = "apps/desktop/src/gui/features/input/keyboard_controller.cpp"
TIMEOUTS = "void KeyboardController::CheckRemoteTimeouts("
# Mỗi mục: tệp, hàm (None là cả tệp), điều phải giữ, mẫu phải khớp đúng một lần trong hàm.
WIRING = (
    (PEER_EVENTS, ADVERTISE, "only the process that decodes input may advertise frames",
     r'if \(!managed_host_frontend_ \|\| id\.rfind\("lan/", 0\) == 0\)\s*'
     r'information\["host_info"\]\["input_frame_version"\] = input_frame::kVersion;'),
    (PEER_EVENTS, None, "a closed session must forget the version of its host",
     r"props->input_frame_version_ = 0;"),
    (PEER_DATA, RECEIVE, "the controller must read the version from the host information",
     r"props->input_frame_version_ = remote_action\.i\.input_frame_version;"),
    (PEER_DATA, RECEIVE, "the host must decode a frame, and JSON otherwise",
     r"is_input_frame \? !input_frame::Decode\(data, size, remote_action\)\s*"
     r": !remote_action\.from_json\(json_str\)"),
    (GUI_RUNTIME, SEND, "every peer must get the encoding it advertised",
     r"message = payload\.For\(props->input_frame_version_\);"),
    (GUI_RUNTIME, SEND, "the ordered path of older hosts must stay JSON",
     r"legacy\.Send\(props->peer_, payload\.Json\(\), text,"),
    (GUI_RUNTIME, SEND, "only absolute hover moves may use the unreliable channel",
     r"mouse_move && !action\.m\.relative\s*\? MiniRtcSendDataFrame\(props->peer_, message\.data\(\), "
     r"message\.size\(\),\s*props->data_label_\.c_str\(\)\)\s*: MiniRtcSendReliableDataFrame\(\s*props->peer_, "
     r"message\.data\(\), message\.size\(\),\s*props->keyboard_label_\.c_str\(\)\)"),
)

EXPIRY = (
    (KEYBOARD_CONTROLLER, TIMEOUTS, "only a peer that sends keyboard_state may have its held keys expire",
     r'if \(state\.keyboard_state_seen\) \{\s*const auto expired = it\+\+;\s*'
     r'ReleaseRemotePressedKeysLocked\(expired->first, "keyboard_heartbeat_timeout"\);'),
)
# Vòng lặp qua các peer (sau phần thử lại các lần nhả đã hẹn trong pending_key_releases_) chỉ được nhả trong nhánh
# trên: không nhả, tiêm hay xoá phím đang giữ của peer nào khác.
PEER_LOOP = "for (auto it = remote_states_.begin(); it != remote_states_.end();)"
EXPIRY_FORBIDDEN = re.compile(
    r"\b(?:ApplyRemoteKey|InjectRemoteKey|SendMacKeyboardCommand|ReleaseRemotePressedKeys)\s*\(|pressed_keys\.erase\(")


KEY_INCLUDES = tuple(Path(item) for item in (
    "apps/desktop/src/platform/common/input", "apps/desktop/src/device_controller", "apps/desktop/src/common",
    "apps/desktop/src/log", "libs/wire/include"))
KEY_TEST_DIR = "apps/desktop/tests"
# Mỗi test: tệp, dòng báo đạt, các hàm hệ thống mà test phải thay bằng bản giả.
MACOS_KEY_TESTS = (
    ("macos_key_event_test.cpp", "macos_key_event_test passed",
     ("CGEventPost", "CGEventSourceFlagsState", "IOHIDSetModifierLockState")),
    ("macos_keyboard_capturer_test.cpp", "macOS keyboard capture: PASS", ()),
    ("macos_keyboard_tap_state_test.cpp", "macOS keyboard tap state: PASS", ("CGEventTapCreate",)),
)
# Phím mở rộng (F20-F24, Stop, phím media) dựng bằng NSEvent trong tệp Objective-C++ riêng, nên mọi test nạp
# keyboard_capturer.cpp phải biên dịch kèm tệp này và AppKit, như target test của xmake.
MACOS_KEY_SOURCES = (Path("apps/desktop/src/platform/macos/input/keyboard/extended_keys.mm"),)
MACOS_KEY_LIBRARIES = ("-framework", "AppKit", "-framework", "ApplicationServices", "-framework", "Carbon",
                       "-framework", "IOKit")
WINDOWS_KEY_TESTS = (
    ("windows_key_injection_test.cpp", "windows_key_injection_test passed", ()),
    ("windows_keyboard_capturer_test.cpp", "keyboard capture scenarios: PASS", ("SendInput", "SetWindowsHookExW")),
)
# Hàm tác động lên phiên của người dùng: gửi phím, đổi layout hay nguồn nhập. Test chỉ được nhắc tới chúng trong
# dòng #define thay thế.
LIVE_INPUT_CALLS = re.compile(
    r"\b(?:CGEventPost(?:ToPid|ToPSN)?|IOHIDPostEvent|TISSelectInputSource|TISEnableInputSource|SendInput|"
    r"keybd_event|LoadKeyboardLayout[AW]?|ActivateKeyboardLayout)\s*\(")


def run_test_binary(binary, name, marker):
    result = subprocess.run([str(binary)], capture_output=True, text=True, errors="replace", timeout=600,
                            stdin=subprocess.DEVNULL)
    if result.returncode == 0 and any(line.endswith(marker) for line in result.stdout.splitlines()):
        return []
    lines = [line for line in (result.stdout + result.stderr).splitlines() if line.startswith("FAIL")]
    return lines[:10] or [f"{name}: exit {result.returncode}: {result.stderr.strip()[:300]}"]


def live_input_problems(root, tests):
    """Test nào có thể gửi phím thật thì không được chạy trên máy đang có người dùng."""
    problems = []
    for name, _, mocked in tests:
        text = (root / KEY_TEST_DIR / name).read_text(encoding="utf-8")
        code = re.sub(r"//[^\n]*", "", text)
        for function in mocked:
            if not re.search(rf"^#define {function} \S", code, re.M):
                problems.append(f"{name}: {function} must be replaced before the key code is included")
        problems += [f"{name}: must not call {match.group(0).rstrip('( ')}"
                     for match in LIVE_INPUT_CALLS.finditer(code)]
        if "SendKeyboardCommand" in code and not {"CGEventPost", "SendInput"} & set(mocked):
            problems.append(f"{name}: injects keys without replacing the system call that posts them")
    return problems


def run_key_tests(root, tests, includes, libraries, sources=()):
    problems = live_input_problems(root, tests)
    if problems:
        return problems
    compiler = gates.find_cxx()
    if not compiler:
        return ["needs a C++ compiler"]
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-keys-") as directory:
        for name, marker, _ in tests:
            binary = Path(directory) / (Path(name).stem + (".exe" if os.name == "nt" else ""))
            files = [root / KEY_TEST_DIR / name, *(root / item for item in sources)]
            error = gates.compile_cxx(compiler, files, binary,
                                      [root / item for item in (*includes, *KEY_INCLUDES)], libraries=libraries)
            problems += [f"cannot build {name}: {error}"] if error else run_test_binary(binary, name, marker)
    return problems


def run_wire_test(root, source, marker, extra=(), includes=()):
    """Biên dịch một test của libs/wire cùng remote_action.cpp rồi chạy; trả về danh sách vấn đề."""
    compiler = gates.find_cxx()
    include = gates.find_nlohmann_include()
    if not compiler or not include:
        missing = "a C++ compiler" if not compiler else "nlohmann_json headers (CROSSDESK_NLOHMANN_INCLUDE)"
        if sys.platform.startswith("linux"):
            raise Skip(f"needs {missing}")
        return [f"needs {missing}"]
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-input-") as directory:
        binary = Path(directory) / ("test.exe" if os.name == "nt" else "test")
        sources = [root / item for item in (source, gates.REMOTE_ACTION_SOURCE, *extra)]
        error = gates.compile_cxx(compiler, sources, binary,
                                  [root / "libs/wire/include", include, *(root / item for item in includes)])
        if error:
            return [f"cannot build {source}: {error}"]
        return run_test_binary(binary, source, marker)


def pattern_problems(root, wiring):
    """Các dòng nối không còn khớp đúng một lần trong hàm của chúng; `wiring` có dạng như WIRING."""
    problems = []
    for path, signature, rule, pattern in wiring:
        text = (root / path).read_text(encoding="utf-8")
        body = gates.function_body(text, signature) if signature else text
        found = len(re.findall(pattern, body or ""))
        if found != 1:
            problems.append(f"{path}: {rule} (expected one match, found {found})")
    return problems


def wiring_problems(root):
    problems = pattern_problems(root, WIRING)
    # Chỗ thứ hai quảng bá sẽ đi vòng qua điều kiện ở trên, ví dụ frontend Windows nối với service bản cũ.
    for path in sorted((root / "apps/desktop/src").rglob("*.cpp")):
        text = path.read_text(encoding="utf-8", errors="replace")
        count = len(re.findall(r'"input_frame_version"\]\s*=|\bi\.input_frame_version\s*=[^=]', text))
        allowed = 1 if path == root / PEER_EVENTS else 0
        if count > allowed:
            problems.append(f"{path.relative_to(root).as_posix()}: advertise input frames in SendHostInformation only")
    return problems


@gate("input-frames", 20)
def gate_input_frames(context):
    return run_wire_test(context.root, FRAME_TEST, FRAME_MARKER)


@gate("input-frame-wiring", 20)
def gate_input_frame_wiring(context):
    return wiring_problems(context.root)


def key_expiry_problems(root):
    problems = pattern_problems(root, EXPIRY)
    body = gates.function_body((root / KEYBOARD_CONTROLLER).read_text(encoding="utf-8"), TIMEOUTS) or ""
    loop = body[body.find(PEER_LOOP):] if body.count(PEER_LOOP) == 1 else ""
    if (not loop or len(re.findall(r"ReleaseRemotePressedKeysLocked\(", loop)) != 1
            or EXPIRY_FORBIDDEN.search(loop)):
        problems.append(f"{KEYBOARD_CONTROLLER}: CheckRemoteTimeouts may release only the keys of a peer that sends "
                        "keyboard_state, so a modifier held by MCP key_down or an older controller stays held")
    return problems


@gate("remote-key-expiry", 20)
def gate_remote_key_expiry(context):
    return key_expiry_problems(context.root)


@gate("macos-key-events", 23)
def gate_macos_key_events(context):
    if sys.platform != "darwin":
        raise Skip("builds key events with Quartz and reads the layouts of macOS")
    return run_key_tests(context.root, MACOS_KEY_TESTS, [Path("apps/desktop/src/platform/macos/input")],
                         list(MACOS_KEY_LIBRARIES), MACOS_KEY_SOURCES)


@gate("windows-key-injection", 23)
def gate_windows_key_injection(context):
    if os.name != "nt":
        raise Skip("reads the keyboard layout tables of Windows")
    return run_key_tests(context.root, WINDOWS_KEY_TESTS, [Path("apps/desktop/src/platform/windows/input")],
                         ["-luser32"])
