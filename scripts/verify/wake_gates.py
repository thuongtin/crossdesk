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
chạy được trên cả ba máy.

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
CLI_MARKER = "wake cli: device lookup, stored list and arguments passed"
DESKTOP_TEST = "apps/desktop/tests/wake_desktop_test.cpp"
DESKTOP_INCLUDES = ("apps/desktop/src/gui", "apps/desktop/src/gui/assets/localization", "libs/wire/include")
DESKTOP_LIBRARIES = {"darwin": ["-framework", "CoreFoundation"]}
DESKTOP_MARKER = "wake desktop: dialog texts, hidden sessions and message sizes passed"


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
    result = subprocess.run([str(binary), str(config)], capture_output=True, text=True, errors="replace",
                            timeout=120, stdin=subprocess.DEVNULL)
    if result.returncode == 0 and CLI_MARKER in result.stdout.splitlines():
        return []
    return [f"{CLI_TEST}: exit {result.returncode}"] + (result.stdout + result.stderr).strip().splitlines()[:10]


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
    compiler, include = find_tools()
    if not compiler:
        return [include]
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-wake-") as directory:
        binary = Path(directory) / ("desktop.exe" if os.name == "nt" else "desktop")
        includes = [root / WAKE_DIR / "include", *(root / item for item in DESKTOP_INCLUDES), include]
        error = gates.compile_cxx(compiler, [root / DESKTOP_TEST], binary, includes,
                                  libraries=DESKTOP_LIBRARIES.get(sys.platform, ()))
        if error:
            return [f"cannot build {DESKTOP_TEST}: {error}"]
        result = subprocess.run([str(binary)], capture_output=True, text=True, encoding="utf-8",
                                errors="replace", timeout=120, stdin=subprocess.DEVNULL)
    if result.returncode == 0 and DESKTOP_MARKER in result.stdout.splitlines():
        return []
    lines = (result.stdout + result.stderr).strip().splitlines()
    return [f"{DESKTOP_TEST}: exit {result.returncode}"] + lines[:10]
