"""Cổng lớp 16: gói đánh thức sai máy, máy nhờ bị lợi dụng, hoặc lượt đánh thức không có hồi kết.

Đánh thức qua LAN không có phản hồi: gói sai một byte, ra nhầm card mạng hay tới nhầm LAN đều trông
hệt như máy đích không hỗ trợ. Một máy đang bật lại nhận lời gửi hộ, nên luật "ai được nhờ, được gửi
tới MAC nào, bao nhiêu lần" phải đúng với cả dữ liệu cố ý sai. Cổng biên dịch test thật của
`libs/wake` và chạy nó với nhiều seed: mỗi vòng so phân tích MAC/IPv4, chọn máy nhờ, quyết định gửi
hộ và máy trạng thái của một lượt đánh thức với mô hình viết độc lập, cộng một lần gửi gói thật qua
loopback. Không gói nào rời máy.

CLI biên dịch ở C++17 còn thư viện ở C++20, nên cổng cũng biên dịch riêng các header công khai ở
C++17 nghiêm ngặt: clang chỉ cảnh báo, còn MSVC và gcc thì dừng bản build.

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


def check_headers_as_cxx17(compiler, headers, includes, directory):
    """Biên dịch mọi header công khai ở C++17 nghiêm ngặt; trả về None hoặc các dòng lỗi đầu tiên."""
    source = Path(directory) / "headers.cpp"
    source.write_text("".join(f'#include "{header.name}"\n' for header in headers), encoding="utf-8")
    command = [compiler, "-std=c++17", "-pedantic-errors", "-fsyntax-only"]
    command += [f"-I{gates.shell_path(includes[0])}", "-isystem", gates.shell_path(includes[1])]
    result = subprocess.run([*command, gates.shell_path(source)], capture_output=True, text=True,
                            errors="replace", timeout=120, stdin=subprocess.DEVNULL)
    return None if result.returncode == 0 else "\n".join(result.stderr.strip().splitlines()[:10])


@gate("wake-packets", 16)
def gate_wake_packets(context):
    root = context.root / WAKE_DIR
    compiler = gates.find_cxx()
    include = gates.find_nlohmann_include()
    if not compiler or not include:
        missing = "a C++ compiler" if not compiler else "nlohmann_json headers (CROSSDESK_NLOHMANN_INCLUDE)"
        if sys.platform.startswith("linux"):
            raise Skip(f"needs {missing}")
        return [f"needs {missing}"]
    sources = sorted((root / "src").glob("*.cpp"))
    tests = sorted((root / "tests").glob("*.cpp"))
    if not sources or not tests:
        return [f"no sources or no tests under {WAKE_DIR}"]
    problems = []
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-wake-") as directory:
        binary = Path(directory) / ("wake.exe" if os.name == "nt" else "wake")
        error = check_headers_as_cxx17(compiler, sorted((root / "include").glob("*.h")),
                                       (root / "include", include), directory)
        if error:
            problems.append(f"{WAKE_DIR}/include needs more than C++17, which the CLI uses: {error}")
        error = gates.compile_cxx(compiler, [*sources, *tests], binary, [root / "include", include],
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
