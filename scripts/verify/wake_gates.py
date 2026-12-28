"""Cổng lớp 16: gói đánh thức sai máy, máy nhờ bị lợi dụng, hoặc lượt đánh thức không có hồi kết.

Đánh thức qua LAN không có phản hồi: gói sai một byte, ra nhầm card mạng hay tới nhầm LAN đều trông
hệt như máy đích không hỗ trợ. Một máy đang bật lại nhận lời gửi hộ, nên luật "ai được nhờ, được gửi
tới MAC nào, bao nhiêu lần" phải đúng với cả dữ liệu cố ý sai. Cổng biên dịch test thật của
`libs/wake` và chạy nó với nhiều seed: mỗi vòng so phân tích MAC/IPv4, chọn máy nhờ, quyết định gửi
hộ và máy trạng thái của một lượt đánh thức với mô hình viết độc lập, cộng một lần gửi gói thật qua
loopback. Không gói nào rời máy.

CLI biên dịch ở C++17 còn thư viện ở C++20, nên cổng cũng biên dịch riêng các header công khai và lệnh
`crossdesk-cli wake` ở C++17 nghiêm ngặt: clang chỉ cảnh báo, còn MSVC và gcc thì dừng bản build. Test
của lệnh đó chạy với thư mục cấu hình tạm và không gửi gói nào.

Phần của ứng dụng desktop có cổng riêng: lời văn của hộp thoại ở mọi trạng thái và mọi ngôn ngữ, phiên
nền không bao giờ hiện như kết nối của người dùng, và cỡ thông điệp tin cậy. Nó không cần Slint nên
chạy được trên cả ba máy. Danh sách thiết bị và DeskHub cần cả cửa sổ để chạy, nên cổng đọc mã của
chúng: mọi lần tìm phiên ở đó phải bỏ qua phiên nền, trừ những dòng đã liệt kê.

Module được `regression_gates.py` nhập ở cuối tệp để cổng đăng ký vào GATES.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

import regression_gates as gates
from regression_gates import Skip, gate

WAKE_DIR = "libs/wake"
# Seed mặc định của test và bảy seed cố định khác; mỗi seed chạy khoảng một giây.
WAKE_SEEDS = (20261214, 1, 2, 3, 4, 5, 6, 7)
WAKE_ROUNDS = 2000
WAKE_LIBRARIES = {
    "darwin": ["-framework", "SystemConfiguration", "-framework", "CoreFoundation"],
    "win32": ["-lws2_32", "-liphlpapi"],
}
CLI_SOURCES = ("apps/cli/wake_command.cpp", "apps/cli/wake_device.cpp")
CLI_TEST = "apps/cli/tests/wake_device_test.cpp"
CLI_MAIN = "apps/cli/main.cpp"
CLI_ENTRY = "return WakeCommand(WakeArguments(argc, argv));"
# Không bảng mã ANSI nào của Windows chứa được cả chữ Việt lẫn chữ Nhật.
CLI_PORTABLE_FOLDER = "Máy tính để bàn 日本"
CLI_MARKER = "wake cli: device lookup, stored list and arguments passed"
DESKTOP_TEST = "apps/desktop/tests/wake_desktop_test.cpp"
DESKTOP_INCLUDES = ("apps/desktop/src/gui", "apps/desktop/src/gui/assets/localization", "libs/wire/include")
DESKTOP_LIBRARIES = {"darwin": ["-framework", "CoreFoundation"]}
DESKTOP_MARKER = "wake desktop: dialog texts, hidden sessions and message sizes passed"
APPLICATION = "apps/desktop/src/gui/application/gui_application.cpp"
WAKE_RUNTIME = "apps/desktop/src/gui/runtime/wake_runtime.cpp"
# Những hàm vẽ danh sách thiết bị và DeskHub, hoặc làm việc người dùng bấm ở đó. Phiên ứng dụng tự mở để
# nhờ đánh thức không phải của người dùng, nên mỗi lần tìm phiên ở đây phải qua FindShownSession, trừ các
# dòng dưới: hoặc người dùng đang xin kết nối, hoặc chỉ lấy tên máy, hoặc chỉ dành cho kết nối bằng IP.
SHOWN_LOOKUPS = {
    "void GuiApplication::SyncMainWindow()": (),
    "bool GuiApplication::ImportGalleryRecent(": (),
    "void GuiApplication::CloseGalleryWindow()": (),
    "void GuiApplication::GalleryAction(": ("if (auto props = FindRemoteSession(id);\n"
                                            "              props && props->connection_auth_.Get().password_required)",),
    "void GuiApplication::SyncGallery()": (
        "auto controlled = FindRemoteSession(ui_->gallery_control_id);",
        "device.endpoint.empty() ? nullptr : FindRemoteSession(",
        "device.remote_id = id;\n    const auto props = FindRemoteSession(id);",
        "if (const auto active = FindRemoteSession(operation.id);\n"
        "          operation.action == \"connect\" && active && active->FilesOnly()) {",
        "if (const auto active = FindRemoteSession(operation.id)) {",
        'operation.action == "connect" ? FindRemoteSession(operation.id)',
        "{.background = true, .load_saved_password = !operation.password});\n          props = FindRemoteSession(operation.id);",
        "operation.session = FindRemoteSession(operation.id);",
    ),
}
TRANSPORT_ENDS = (
    ("apps/desktop/src/gui/runtime/connection_runtime.cpp", "void GuiRuntime::CloseRemoteSession("),
    ("apps/desktop/src/gui/runtime/connection_runtime.cpp", "void GuiRuntime::CloseConnectionPeer("),
    ("apps/desktop/src/gui/runtime/session_resume_runtime.cpp", "void GuiRuntime::ReleaseResumePeer("),
)
# ID thiết bị do máy chủ báo hiệu cấp: chỗ nào chọn lịch sử kết nối của máy chủ thì cũng chọn hồ sơ đánh thức của nó.
SERVER_SELECTIONS = ("bool GuiApplication::InitializeSettings()", "void GuiApplication::ApplySettingsFromConfig(")
# Đóng DeskHub hay ngắt các máy đang chọn không được kết thúc lượt đánh thức đang nhờ một trong số đó.
DISCONNECT_SHOWN = ("void GuiApplication::CloseGalleryWindow()", "void GuiApplication::GalleryAction(")


def find_tools():
    """Trình biên dịch và thư mục header nlohmann_json; None đứng đầu kèm lý do khi thiếu."""
    compiler = gates.find_cxx()
    include = gates.find_nlohmann_include()
    if compiler and include:
        return compiler, include
    missing = "a C++ compiler" if not compiler else "nlohmann_json headers (CROSSDESK_NLOHMANN_INCLUDE)"
    if sys.platform.startswith("linux"):
        raise Skip(f"needs {missing}")
    return None, f"needs {missing}"


def check_cxx17(compiler, files, includes, directory):
    """Biên dịch các header và tệp nguồn ở C++17 nghiêm ngặt; trả về None hoặc các dòng lỗi đầu tiên."""
    source = Path(directory) / "cxx17.cpp"
    source.write_text("".join(f'#include "{file.as_posix()}"\n' for file in files), encoding="utf-8")
    command = [compiler, "-std=c++17", "-pedantic-errors", "-fsyntax-only"]
    command += [f"-I{gates.shell_path(includes[0])}", "-isystem", gates.shell_path(includes[1])]
    result = subprocess.run([*command, gates.shell_path(source)], capture_output=True, text=True,
                            errors="replace", timeout=120, stdin=subprocess.DEVNULL)
    return None if result.returncode == 0 else "\n".join(result.stderr.strip().splitlines()[:10])


def check_cli(compiler, root, sources, includes, directory):
    """Biên dịch và chạy test của `crossdesk-cli wake`; trả về danh sách vấn đề."""
    binary = Path(directory) / ("cli.exe" if os.name == "nt" else "cli")
    error = gates.compile_cxx(compiler, [root / CLI_TEST, *(root / item for item in CLI_SOURCES), *sources], binary,
                              includes, libraries=WAKE_LIBRARIES.get(sys.platform, ()))
    if error:
        return [f"cannot build {CLI_TEST}: {error}"]
    config = Path(directory) / "config"
    config.mkdir()
    portable = Path(directory) / CLI_PORTABLE_FOLDER
    (portable / "wake").mkdir(parents=True)
    (portable / "wake" / "devices.json").write_bytes(b"not a book")
    result = subprocess.run([str(binary), str(config), str(portable)], capture_output=True, text=True,
                            errors="replace", timeout=120, stdin=subprocess.DEVNULL)
    problems = []
    if CLI_ENTRY not in (root / CLI_MAIN).read_text(encoding="utf-8"):
        problems.append(f"{CLI_MAIN}: read the arguments of wake with WakeArguments, argv loses characters on Windows")
    if result.returncode == 0 and CLI_MARKER in result.stdout.splitlines():
        return problems
    return [*problems, f"{CLI_TEST}: exit {result.returncode}"] + (result.stdout + result.stderr).strip().splitlines()[:10]


def hidden_session_problems(text):
    """Chỗ danh sách thiết bị hoặc DeskHub coi phiên ứng dụng tự mở là kết nối của người dùng."""
    problems = []
    for signature, allowed in SHOWN_LOOKUPS.items():
        name = signature.split("::")[1].split("(")[0]
        body = gates.function_body(text, signature)
        if not body:
            problems.append(f"{APPLICATION}: cannot find {name}")
            continue
        for line in allowed:
            if body.count(line) != 1:
                problems.append(f"{name}: expected one `{' '.join(line.split())}`, found {body.count(line)}")
            body = body.replace(line, "")
        if "FindRemoteSession(" in body:
            problems.append(f"{name}: look up sessions with FindShownSession, or list the line in SHOWN_LOOKUPS")
        if signature in DISCONNECT_SHOWN and " DisconnectSession(" in body:
            problems.append(f"{name}: disconnect with DisconnectShownSession, a wake request may use the session")
        if body.count("RemoveRemoteSession(") != body.count("if (props->ShownToUser()) RemoveRemoteSession(props);"):
            problems.append(f"{name}: remove only sessions shown to the user, a wake request may use the others")
        if "pending_reconnects_.count(id)" in body:
            problems.append(f"{name}: a queued reconnect can belong to a wake request, check mode.hidden")
    return problems


def opened_window_problems(root):
    """Chỗ mở cửa sổ điều khiển mà quên trả chuột, phím và âm thanh cho phiên ẩn vừa thành của người dùng."""
    problems = []
    for path in sorted((root / "apps/desktop/src/gui").rglob("*.cpp")):
        if "stream_window_open_ = true" in path.read_text(encoding="utf-8", errors="replace"):
            problems.append(f"{path.relative_to(root).as_posix()}: open the control window with OpenControlWindow")
    return problems


def lost_transport_problems(root):
    """Chỗ bỏ một kết nối mà không báo cho bộ đánh thức: nó sẽ giữ con trỏ tới kết nối đã huỷ."""
    problems = []
    for path, signature in TRANSPORT_ENDS:
        body = gates.function_body((root / path).read_text(encoding="utf-8"), signature)
        if not body or "wake_->OnTransportGone(" not in body:
            problems.append(f"{path}: {signature.split('::')[1]}...) must report the lost transport to wake_")
    return problems


def server_selection_problems(text):
    """Chỗ đổi máy chủ mà danh sách đánh thức vẫn đứng ở máy chủ cũ, nơi cùng một ID là máy khác."""
    problems = []
    if text.count("settings_.SelectHistoryServer()") != len(SERVER_SELECTIONS):
        problems.append(f"{APPLICATION}: list every function that calls SelectHistoryServer in SERVER_SELECTIONS")
    for signature in SERVER_SELECTIONS:
        _, selected, rest = gates.function_body(text, signature).partition("settings_.SelectHistoryServer()")
        if not selected or "SelectWakeServer(settings_.HistoryDirectory());" not in rest:
            problems.append(f"{APPLICATION}: {signature.split('::')[1]}...) must select the wake list of the same server")
    return problems


def session_epoch_problems(root):
    """Chỗ báo lần chọn máy chủ hiện tại thay cho lần lúc mở phiên: hồ sơ của máy chủ cũ sẽ lọt vào máy chủ mới."""
    text = (root / WAKE_RUNTIME).read_text(encoding="utf-8")
    body = gates.function_body(text, "bool GuiRuntime::ReceiveWakeMessage(") or ""
    if "events->WakeServerEpoch()" in body and "wake_->ServerEpoch()" not in body:
        return []
    return [f"{WAKE_RUNTIME}: ReceiveWakeMessage must pass the server selection its connection was opened under"]


@gate("wake-packets", 16)
def gate_wake_packets(context):
    root = context.root / WAKE_DIR
    compiler, include = find_tools()
    if not compiler:
        return [include]
    sources = sorted((root / "src").glob("*.cpp"))
    tests = sorted((root / "tests").glob("*.cpp"))
    if not sources or not tests:
        return [f"no sources or no tests under {WAKE_DIR}"]
    problems = []
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-wake-") as directory:
        binary = Path(directory) / ("wake.exe" if os.name == "nt" else "wake")
        includes = [root / "include", include]
        headers = sorted((root / "include").glob("*.h"))
        error = check_cxx17(compiler, [*headers, *(context.root / item for item in CLI_SOURCES)], includes, directory)
        if error:
            problems.append(f"{WAKE_DIR}/include or apps/cli needs more than C++17, which the CLI uses: {error}")
        problems += check_cli(compiler, context.root, sources, includes, directory)
        error = gates.compile_cxx(compiler, [*sources, *tests], binary, includes,
                                  libraries=WAKE_LIBRARIES.get(sys.platform, ()))
        if error:
            return [f"cannot build {WAKE_DIR}/tests: {error}"]
        for seed in WAKE_SEEDS:
            result = subprocess.run([str(binary), str(seed), str(WAKE_ROUNDS)], capture_output=True,
                                    text=True, errors="replace", timeout=120, stdin=subprocess.DEVNULL)
            marker = f"wake: rules, parsing and {WAKE_ROUNDS} seeded rounds passed (seed {seed})"
            if result.returncode != 0 or marker not in result.stdout.splitlines():
                lines = (result.stdout + result.stderr).strip().splitlines()
                problems.append(f"seed {seed}: exit {result.returncode}: " + " | ".join(lines[:3])[:400])
    return problems


@gate("wake-desktop", 16)
def gate_wake_desktop(context):
    root = context.root
    application = (root / APPLICATION).read_text(encoding="utf-8")
    problems = hidden_session_problems(application) + server_selection_problems(application)
    problems += opened_window_problems(root) + lost_transport_problems(root) + session_epoch_problems(root)
    compiler, include = find_tools()
    if not compiler:
        return [*problems, include]
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-wake-") as directory:
        binary = Path(directory) / ("desktop.exe" if os.name == "nt" else "desktop")
        includes = [root / WAKE_DIR / "include", *(root / item for item in DESKTOP_INCLUDES), include]
        error = gates.compile_cxx(compiler, [root / DESKTOP_TEST], binary, includes,
                                  libraries=DESKTOP_LIBRARIES.get(sys.platform, ()))
        if error:
            return [*problems, f"cannot build {DESKTOP_TEST}: {error}"]
        result = subprocess.run([str(binary)], capture_output=True, text=True, encoding="utf-8",
                                errors="replace", timeout=120, stdin=subprocess.DEVNULL)
    if result.returncode == 0 and DESKTOP_MARKER in result.stdout.splitlines():
        return problems
    lines = (result.stdout + result.stderr).strip().splitlines()
    return [*problems, f"{DESKTOP_TEST}: exit {result.returncode}"] + lines[:10]
