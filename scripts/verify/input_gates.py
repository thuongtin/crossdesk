"""Cổng lớp 20: input gửi sang máy kia sai nghĩa, hoặc máy bản cũ không còn nhận được input.

Chuột và phím đi bằng khung nhị phân cỡ cố định (`libs/wire/include/input_frame.h`) khi host quảng bá
`input_frame_version`, còn lại vẫn là JSON như trước. Hỏng ở đây không có thông báo nào: người dùng chỉ thấy
chuột đứng im hoặc phím không ăn, và chỉ khi nối với một máy chạy phiên bản khác.

`input-frames` biên dịch và chạy test thật của bộ mã hoá: mỗi seed so từng trường của khung với bản JSON
của cùng sự kiện, đưa khung cụt, khung thừa, khung lật byte và byte ngẫu nhiên vào bộ giải mã, rồi đòi host
không quảng bá (hoặc quảng bá giá trị hỏng) nhận đúng từng byte JSON cũ.

`input-frame-wiring` giữ phần nối dây mà test trên không chạm tới: tiến trình nào được quảng bá, kênh nào
chở loại sự kiện nào, và đường JSON cũ không bao giờ chở khung. Hành vi trong app thật do release-smoke kiểm.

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


def run_wire_test(root, source, marker, extra=()):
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
        error = gates.compile_cxx(compiler, sources, binary, [root / "libs/wire/include", include])
        if error:
            return [f"cannot build {source}: {error}"]
        result = subprocess.run([str(binary)], capture_output=True, text=True, errors="replace", timeout=600,
                                stdin=subprocess.DEVNULL)
    if result.returncode == 0 and marker in result.stdout.splitlines():
        return []
    lines = [line for line in result.stdout.splitlines() if line.startswith("FAIL")]
    return lines[:10] or [f"{source}: exit {result.returncode}: {result.stderr.strip()[:300]}"]


def wiring_problems(root):
    problems = []
    for path, signature, rule, pattern in WIRING:
        text = (root / path).read_text(encoding="utf-8")
        body = gates.function_body(text, signature) if signature else text
        found = len(re.findall(pattern, body or ""))
        if found != 1:
            problems.append(f"{path}: {rule} (expected one match, found {found})")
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
