#!/usr/bin/env python3
"""Chạy toàn bộ kiểm tra hồi quy của fork trên máy hiện tại và in transcript có sentinel.

Transcript là hợp đồng giữa máy chạy và scripts/verify_local.sh: mỗi kiểm tra in đúng một dòng
VERIFY-RESULT, cả lượt được bọc giữa VERIFY-BEGIN và VERIFY-END mang cùng một token. Bên điều phối
không tin exit 0: nó gọi lại file này với --validate để so transcript với kế hoạch mong đợi của
nền tảng (đủ tên kiểm tra, không FAIL, chỉ các SKIP đã khai báo, token khớp, kết thúc trọn vẹn).

Ví dụ:
  python3 scripts/verify/run_checks.py                 # chạy hết trên máy này
  python3 scripts/verify/run_checks.py --list          # liệt kê kiểm tra và lớp lỗi
  python3 scripts/verify/run_checks.py --only ssh-stdin
  python3 scripts/verify/run_checks.py --long          # test có seed chạy nhiều seed hơn
  python3 scripts/verify/run_checks.py --validate log.txt --platform windows --token abc
"""

from __future__ import annotations

import argparse
import concurrent.futures
import os
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import regression_gates as gates  # noqa: E402

PLATFORMS = ("macos", "windows", "wsl", "linux")

# Bộ test Python có sẵn của repo, chạy bằng unittest discover trong từng thư mục.
PYTHON_SUITES = ["scripts/release", ".github/scripts", "localization", "scripts", "scripts/verify"]

# Test C++ độc lập (chỉ cần header), biên dịch thẳng bằng trình biên dịch của máy, không qua xmake.
# Mỗi dòng: tên, lớp lỗi, các thư mục include, dòng phải xuất hiện trong stdout khi đạt.
CPP_TESTS = [
    ("join_tracking_test", 5, [], "join_tracking_test passed"),
    ("frame_wait_hint_test", 5, ["apps/desktop/src/gui", "libs/wire/include"], "frame_wait_hint_test passed"),
    ("session_resume_test", 5, ["apps/desktop/src"], "session_resume_test passed"),
    ("clipboard_flow_test", 3, [], "clipboard_flow_test passed"),
    ("clipboard_log_limiter_test", 3, ["apps/desktop/src/gui"], "clipboard_log_limiter_test passed"),
    ("clipboard_property_test", 3, ["apps/desktop/src/gui", "apps/desktop/src", "libs/wire/include"],
     "clipboard_property_test: URI and web protocol properties passed"),
    ("rich_clipboard_property_test", 3,
     ["apps/desktop/src/gui", "apps/desktop/src", "apps/desktop/src/tools", "libs/wire/include"],
     "rich_clipboard_property_test: protocol, format and two-machine sync properties passed"),
    ("window_fit_scale_test", 4, ["apps/desktop/src/gui"], "window_fit_scale_test passed"),
    ("session_return_policy_test", 2, ["apps/desktop/src"], "session_return_policy_test passed"),
    ("udp_impairment_test", 5, ["apps/desktop/tests"], "udp_impairment_test passed"),
    ("bench_metrics_test", 5, ["apps/desktop/tests"], "bench_metrics_test passed"),
    ("bench_file_load_test", 5,
     ["apps/desktop/tests", "apps/desktop/src/gui/features/file_transfer", "libs/controller/include",
      "libs/wire/include", "deps/submodules/minirtc/src/api"],
     "bench_file_load_test passed"),
    ("diagnostic_sources_test", 13,
     ["apps/desktop/src/gui", "libs/diagnostics/include", "deps/submodules/minirtc/src/api"],
     "diagnostic_sources_test passed"),
    ("test_profile_test", 14, ["apps/desktop/src"], "test_profile_test passed"),
    ("test_frame_export_test", 14, ["apps/desktop/src"], "test_frame_export_test passed"),
    ("config_file_commit_test", 15, ["apps/desktop/src"], "config_file_commit_test passed"),
    ("still_frame_refresh_test", 17, ["apps/desktop/src/screen_capturer"], "still_frame_refresh_test passed"),
    ("lan_start_bitrate_test", 17, ["apps/desktop/src"], "lan_start_bitrate_test passed"),
    ("test_release_smoke_core_test", 18, ["apps/desktop/src"], "test_release_smoke_core_test passed"),
    ("test_release_smoke_typing_test", 24, ["apps/desktop/src/gui"], "test_release_smoke_typing_test passed"),
    ("transfer_pacer_test", 5,
     ["apps/desktop/src/gui/features/file_transfer", "libs/controller/include", "libs/wire/include"],
     "transfer_pacer_test passed"),
    ("session_viewport_test", 19, ["apps/desktop/src/gui", "libs/wire/include"], "session_viewport_test passed"),
    ("hdr_tone_map_test", 21, ["apps/desktop/src/platform/windows/screen_capturer"], "hdr_tone_map_test passed"),
    ("display_switch_test", 22,
     ["apps/desktop/src", "apps/desktop/src/gui", "apps/desktop/tests", "libs/wire/include",
      "deps/submodules/minirtc/src/api"],
     "display_switch_test passed"),
    ("controller_display_routing_test", 22, ["apps/desktop/src"], "controller_display_routing_test passed"),
    ("match_screen_test", 25, ["apps/desktop/src", "apps/desktop/src/gui", "apps/desktop/tests", "libs/wire/include"],
     "match_screen_test passed"),
    ("display_resolution_wire_test", 25, ["libs/wire/include"], "display_resolution_wire_test passed"),
    ("exact_display_wire_test", 25, ["libs/wire/include"], "exact_display_wire_test passed"),
    ("virtual_display_modes_test", 25,
     ["apps/desktop/tests/standalone", "apps/desktop/src", "apps/desktop/src/common", "apps/desktop/src/gui",
      "libs/wire/include"],
     "virtual_display_modes_test passed"),
    ("match_screen_settings_test", 25, ["apps/desktop/src", "apps/desktop/src/gui", "libs/wire/include"],
     "match_screen_settings_test passed"),
    ("mobile_unlock_route_test", 27, ["libs/controller/src"], "mobile_unlock_route_test passed"),
    ("display_restore_record_test", 25,
     ["apps/desktop/tests/standalone", "apps/desktop/src", "apps/desktop/src/common", "apps/desktop/src/gui",
      "apps/desktop/src/platform/windows/screen_capturer", "apps/desktop/tests", "libs/wire/include"],
     "display_restore_record_test passed"),
    ("late_display_modes_test", 25,
     ["apps/desktop/tests/standalone", "apps/desktop/src", "apps/desktop/src/common", "apps/desktop/src/gui",
      "apps/desktop/src/platform/windows/screen_capturer", "apps/desktop/tests", "libs/wire/include"],
     "late_display_modes_test passed"),
]
CPP_TEST_TIMEOUT = 120
# Thư viện hệ thống phải link thêm theo nền tảng (Winsock cho test dùng socket thật).
CPP_TEST_LIBRARIES = {
    "udp_impairment_test": {"windows": ["-lws2_32"]},
    "lan_start_bitrate_test": {"windows": ["-lws2_32"]},
    # Trên Windows test này dựng bộ quy đổi thật bằng WARP.
    "hdr_tone_map_test": {"windows": ["-ld3d11", "-ldxgi", "-ld3dcompiler", "-luser32"]},
}
# Nguồn .cpp phải biên dịch cùng test (đường dẫn tính từ gốc repo).
CPP_TEST_SOURCES = {
    "transfer_pacer_test": ["libs/wire/src/file_transfer.cpp"],
    "bench_file_load_test": ["libs/wire/src/file_transfer.cpp"],
    "display_resolution_wire_test": ["libs/wire/src/remote_action.cpp"],
    "exact_display_wire_test": ["libs/wire/src/remote_action.cpp"],
    # Bộ định tuyến khung của upstream (DisplayWindowFrames) là phần chính của mô phỏng chuyển màn hình.
    "display_switch_test": ["apps/desktop/src/gui/runtime/display_window_frames.cpp"],
    # Từ v1.7.12 RestoreAll của upstream nằm trong .cpp; log và private_file dùng bản thay trong
    # apps/desktop/tests/standalone vì máy kiểm không có spdlog và OpenSSL.
    "virtual_display_modes_test": [
        "apps/desktop/src/gui/runtime/display_resolution_restoration.cpp",
        "apps/desktop/tests/standalone/private_file.cpp",
    ],
    "display_restore_record_test": [
        "apps/desktop/src/gui/runtime/display_resolution_restoration.cpp",
        "apps/desktop/tests/standalone/private_file.cpp",
    ],
    "late_display_modes_test": [
        "apps/desktop/src/gui/runtime/display_resolution_restoration.cpp",
        "apps/desktop/tests/standalone/private_file.cpp",
    ],
}
# --long đặt biến này cho mọi test C++; test nào có nhiều seed thì chạy nhiều seed hơn.
LONG_MODE_ENV = "CROSSDESK_VERIFY_LONG"

# SKIP hợp lệ duy nhất, theo nền tảng; mọi SKIP khác làm transcript không đạt.
ALLOWED_SKIPS = {
    "shellcheck": {"windows", "wsl", "linux"},
    "macos-helper-layout": {"windows"},
    "macos-uninstall-failure": {"windows"},
    "version-order-cpp": {"linux"},
    "diagnostic-redaction": {"linux"},
    "wake-packets": {"linux"},
    "wake-desktop": {"linux"},
    "rich-clipboard-capability": {"linux"},
    "input-frames": {"linux"},
    "slint-layout": {"windows", "wsl", "linux"},
    "macos-bundle-install": {"windows", "wsl", "linux"},
    # Ảnh cửa sổ thật trên Windows là việc làm tay trong phiên có màn hình (docs/VERIFY.md, Chưa phủ).
    "gui-window-capture": {"windows"},
    # Hook CBT chặn cửa sổ test tự lấy foreground chỉ có trên Windows; macOS dùng test-profile-wiring.
    "win-activation-guard": {"macos", "wsl", "linux"},
    # Mã bắt phím và tiêm phím dựng sự kiện bằng API và bảng layout của đúng hệ điều hành đó.
    "macos-key-events": {"windows", "wsl", "linux"},
    "windows-key-injection": {"macos", "wsl", "linux"},
    "packet-key-text": {"linux"},
    "remote-text-cancel": {"linux"},
    "macos-typed-text": {"windows", "wsl", "linux"},
    # WSL có đủ Xvfb và gói dev nên không được bỏ qua; máy Linux khác có thể thiếu.
    "linux-x11-typing": {"macos", "windows", "linux"},
}
# Cổng chỉ có trong kế hoạch khi lượt chạy được giao bản build GUI (--gui-binary / --expect-gui);
# cổng ở GUI_PLATFORM_ONLY chỉ có trên các nền tảng đã nêu.
GUI_GATES = ("gui-smoke-fuzz", "gui-window-capture", "release-smoke")
GUI_PLATFORM_ONLY = {"gui-window-capture": {"windows"}, "release-smoke": {"macos", "windows"}}

DETAIL_LIMIT = 60
STATUSES = ("PASS", "FAIL", "SKIP")


def detect_platform():
    if sys.platform == "darwin":
        return "macos"
    if os.name == "nt" or sys.platform in ("cygwin", "msys"):
        return "windows"
    try:
        version = Path("/proc/version").read_text(errors="replace").lower()
    except OSError:
        version = ""
    return "wsl" if "microsoft" in version else "linux"


def plan_names(artefacts, gui=False, platform_name=None):
    """Các kiểm tra của một lượt chạy; platform_name=None (như --list) giữ mọi cổng theo nền tảng."""
    def planned(name):
        if name == "build-path-artefacts":
            return artefacts
        if name in GUI_GATES:
            return gui and (platform_name is None or platform_name in GUI_PLATFORM_ONLY.get(name, {platform_name}))
        return True

    names = [f"py/{suite}" for suite in PYTHON_SUITES]
    names += [f"cpp/{name}" for name, _, _, _ in CPP_TESTS]
    names += [name for name in gates.GATES if planned(name)]
    return names


def bug_class(name):
    if name.startswith("py/"):
        return "-"
    if name.startswith("cpp/"):
        return str(next(entry[1] for entry in CPP_TESTS if f"cpp/{entry[0]}" == name))
    return str(gates.GATES[name][1])


class Redactor:
    """Thay đường dẫn riêng của máy (home, thư mục tạm) bằng nhãn cố định trước khi in."""

    def __init__(self, root):
        pairs = [(str(root), "<root>"), (str(Path(tempfile.gettempdir()).resolve()), "<tmp>"),
                 (tempfile.gettempdir(), "<tmp>"), (str(Path.home()), "~")]
        variants = []
        for raw, label in pairs:
            # Cả dạng gạch chéo xuôi lẫn dạng repr() với hai dấu gạch ngược mà traceback hay in.
            for value in {raw, raw.replace("\\", "/"), raw.replace("\\", "\\\\")}:
                if len(value) > 3:
                    variants.append((value, label))
        # Thay chuỗi dài trước để <root> nằm trong home không bị cắt thành "~/...".
        self.pairs = sorted(variants, key=lambda pair: -len(pair[0]))

    # Lưới cuối: tên tài khoản trong mọi đường dẫn home còn sót (kể cả máy khác), không chỉ của máy này.
    USER_HOME = re.compile(r"(/Users/|/home/|[A-Za-z]:(?:\\\\|\\|/)Users(?:\\\\|\\|/))"
                           r"(?!Shared\b|Public\b|<)[^\\/\s'\"]+")

    def __call__(self, text):
        for value, label in self.pairs:
            text = text.replace(value, label)
        return self.USER_HOME.sub(r"\1<user>", text)


class Transcript:
    def __init__(self, redactor):
        self.redact = redactor
        self.counts = {status: 0 for status in STATUSES}

    def line(self, text):
        print(text, flush=True)

    def detail(self, text):
        for piece in str(text).splitlines() or [""]:
            self.line("  | " + self.redact(piece.rstrip()))

    def result(self, name, status, seconds, reason, details=()):
        details = list(details)
        for item in details[:DETAIL_LIMIT]:
            self.detail(item)
        if len(details) > DETAIL_LIMIT:
            self.detail(f"... {len(details) - DETAIL_LIMIT} more lines")
        self.counts[status] += 1
        reason = self.redact(" ".join(str(reason).split())) or "-"
        self.line(f"VERIFY-RESULT {name} {status} {seconds:.1f}s {reason}")


def commit_label(root):
    configured = os.environ.get("CROSSDESK_VERIFY_COMMIT")
    if configured:
        return configured
    try:
        head = subprocess.run(["git", "rev-parse", "--short=12", "HEAD"], cwd=root, capture_output=True,
                              text=True, timeout=30)
        dirty = subprocess.run(["git", "status", "--porcelain"], cwd=root, capture_output=True, text=True,
                               timeout=60)
    except (OSError, subprocess.SubprocessError):
        return "unknown"
    if head.returncode != 0:
        return "unknown"
    return head.stdout.strip() + ("+dirty" if dirty.stdout.strip() else "")


def compiler_label(compiler):
    if not compiler:
        return "none"
    try:
        result = subprocess.run([compiler, "--version"], capture_output=True, text=True, errors="replace",
                                timeout=60)
        first = (result.stdout or result.stderr).strip().splitlines()[0]
    except (OSError, subprocess.SubprocessError, IndexError):
        first = "unknown"
    return f"{Path(compiler).name} ({first})".replace(" ", "_")


UNITTEST_RAN = re.compile(r"^Ran (\d+) tests? in ", re.M)
UNITTEST_OK = re.compile(r"^OK(?: \((.*)\))?\s*$", re.M)


def run_python_suite(root, suite):
    """Chạy unittest discover; đạt khi exit 0, có dòng "Ran N" với N > 0 và dòng OK."""
    directory = root / suite
    if not directory.is_dir():
        return "FAIL", "suite directory is missing", []
    # PYTHONUTF8: mã hoá mặc định của Windows là cp1252, còn các script phát hành luôn chạy với UTF-8.
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", PYTHONIOENCODING="utf-8", PYTHONUTF8="1")
    command = [sys.executable, "-B", "-m", "unittest", "discover", "-p", "test_*.py"]
    try:
        result = subprocess.run(command, cwd=directory, capture_output=True, text=True, errors="replace",
                                env=env, timeout=900)
    except subprocess.TimeoutExpired:
        return "FAIL", "timed out after 900s", []
    output = (result.stdout + result.stderr).strip()
    ran = UNITTEST_RAN.findall(output)
    passed = UNITTEST_OK.search(output)
    count = int(ran[-1]) if ran else 0
    if result.returncode != 0 or not passed or count == 0:
        return "FAIL", f"exit {result.returncode}, ran {count} tests", head_and_tail(output)
    extra = f" ({passed.group(1)})" if passed.group(1) else ""
    return "PASS", f"ran {count} tests{extra}", []


def head_and_tail(output, head=12, tail=30):
    """Giữ cả phần đầu (thường là thông báo lỗi) lẫn phần cuối của output dài."""
    lines = output.splitlines()
    if len(lines) <= head + tail:
        return lines
    return lines[:head] + [f"... {len(lines) - head - tail} lines omitted ..."] + lines[-tail:]


def cpp_libraries(name, platform_name):
    return CPP_TEST_LIBRARIES.get(name, {}).get(platform_name, [])


def compile_cpp_test(root, compiler, work, entry, platform_name):
    name, _, includes, _ = entry
    source = root / "apps" / "desktop" / "tests" / f"{name}.cpp"
    if not source.is_file():
        return f"missing source {gates.relative(root, source)}"
    output = work / (name + (".exe" if os.name == "nt" else ""))
    # Vài header của libs/wire dùng nlohmann_json; test nào không cần thì có thêm đường include cũng vô hại.
    nlohmann = gates.find_nlohmann_include()
    paths = [root / item for item in includes] + ([nlohmann] if nlohmann else [])
    try:
        sources = [source] + [root / item for item in CPP_TEST_SOURCES.get(name, [])]
        error = gates.compile_cxx(compiler, sources, output, paths,
                                  libraries=cpp_libraries(name, platform_name))
    except subprocess.TimeoutExpired:
        return "compile timed out"
    return error


def run_cpp_test(root, work, entry, compile_error, long_mode=False):
    """Chạy một test C++ đã biên dịch với thư mục làm việc là cây đang kiểm.

    Vài test đọc mã nguồn thật bằng cách đi ngược từ thư mục làm việc lên gốc repo, nên chạy từ
    chỗ khác thì chúng đọc nhầm checkout của người gọi (cây tạm của prove_regressions.py bị bỏ qua).
    """
    name, _, _, marker = entry
    if compile_error:
        return "FAIL", "compile failed", compile_error.splitlines()
    binary = work / (name + (".exe" if os.name == "nt" else ""))
    env = dict(os.environ)
    env.pop(LONG_MODE_ENV, None)
    if long_mode:
        env[LONG_MODE_ENV] = "1"
    timeout = CPP_TEST_TIMEOUT * (10 if long_mode else 1)
    try:
        result = subprocess.run([str(binary)], cwd=root, capture_output=True, text=True, errors="replace",
                                timeout=timeout, stdin=subprocess.DEVNULL, env=env)
    except subprocess.TimeoutExpired:
        return "FAIL", f"timed out after {timeout}s", []
    output = (result.stdout + result.stderr).strip()
    if result.returncode != 0:
        return "FAIL", f"exit {result.returncode}", head_and_tail(output)
    if marker not in result.stdout.splitlines():
        return "FAIL", "exit 0 but the success line is missing", head_and_tail(output)
    return "PASS", marker, []


def enforce_skip_policy(name, platform_name, status, reason):
    """SKIP ngoài ALLOWED_SKIPS thành FAIL ngay khi chạy, để lượt chạy trực tiếp cũng exit khác 0."""
    if status == "SKIP" and platform_name not in ALLOWED_SKIPS.get(name, ()):
        return "FAIL", f"skip not allowed on {platform_name}: {reason}"
    return status, reason


def run_all(args):
    root = Path(args.root).resolve()
    platform_name = args.platform or detect_platform()
    token = args.token or secrets.token_hex(8)
    names = plan_names(bool(args.artefacts), bool(args.gui_binary), platform_name)
    if args.only:
        unknown = [name for name in args.only if name not in names]
        if unknown:
            print(f"unknown check name(s): {' '.join(unknown)}", file=sys.stderr)
            return 2
        names = [name for name in names if name in args.only]

    redact = Redactor(root)
    transcript = Transcript(redact)
    compiler = gates.find_cxx()
    nlohmann = gates.find_nlohmann_include()
    transcript.line(f"VERIFY-BEGIN platform={platform_name} token={token} commit={commit_label(root)}")
    transcript.line(f"VERIFY-INFO python={sys.version.split()[0]} cxx={compiler_label(compiler)} "
                    f"nlohmann={'found' if nlohmann else 'missing'} mode={'long' if args.long else 'short'}")
    transcript.line("VERIFY-PLAN " + " ".join(names))

    cpp_entries = [entry for entry in CPP_TESTS if f"cpp/{entry[0]}" in names]
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-") as temp:
        work = Path(temp)
        compile_errors = {}
        if cpp_entries and compiler:
            # Biên dịch song song ngay từ đầu, trong lúc các bộ test Python chạy.
            pool = concurrent.futures.ThreadPoolExecutor(max_workers=min(4, len(cpp_entries)))
            futures = {entry[0]: pool.submit(compile_cpp_test, root, compiler, work, entry, platform_name)
                       for entry in cpp_entries}
        else:
            pool, futures = None, {}
        try:
            for name in names:
                started = time.monotonic()
                if name.startswith("py/"):
                    status, reason, details = run_python_suite(root, name[3:])
                elif name.startswith("cpp/"):
                    entry = next(item for item in cpp_entries if f"cpp/{item[0]}" == name)
                    if not compiler:
                        status, reason, details = "FAIL", "no C++ compiler found (set CXX)", []
                    else:
                        try:
                            compile_errors[name] = futures[entry[0]].result()
                        except Exception as error:  # Lỗi lạ khi biên dịch vẫn phải thành FAIL.
                            compile_errors[name] = f"{type(error).__name__}: {error}"
                        status, reason, details = run_cpp_test(root, work, entry, compile_errors[name], args.long)
                else:
                    context = gates.Context(root, args.artefacts or (), args.gui_binary)
                    status, details = gates.run_gate(name, context)
                    details = list(details) + [f"note: {item}" for item in context.notes]
                    problems = [item for item in details if not item.startswith("note: ")]
                    if status == "PASS":
                        reason = "ok"
                    elif status == "SKIP":
                        reason = problems[0] if problems else "skipped"
                        details = details[1:]
                    else:
                        reason = f"{len(problems)} problem(s)"
                status, reason = enforce_skip_policy(name, platform_name, status, reason)
                transcript.result(name, status, time.monotonic() - started, reason, details)
        finally:
            if pool:
                pool.shutdown(wait=True)

    counts = transcript.counts
    transcript.line(f"VERIFY-SUMMARY pass={counts['PASS']} fail={counts['FAIL']} skip={counts['SKIP']}")
    transcript.line(f"VERIFY-END {token}")
    return 1 if counts["FAIL"] else 0


RESULT_LINE = re.compile(r"^VERIFY-RESULT (\S+) (PASS|FAIL|SKIP) ([0-9]+\.[0-9])s (.+)$")
SUMMARY_LINE = re.compile(r"^VERIFY-SUMMARY pass=(\d+) fail=(\d+) skip=(\d+)$")


def validate_transcript(text, platform_name, token, artefacts, long_mode=False, gui=False):
    """Kiểm một transcript; trả về (danh sách vấn đề, tóm tắt). Danh sách rỗng nghĩa là đạt.

    long_mode: lượt chạy được yêu cầu --long, nên VERIFY-INFO phải ghi mode=long; máy xa bỏ qua cờ
    mà vẫn báo đạt thì đó là lượt ngắn đội lốt lượt dài. gui: lượt chạy được giao bản build GUI, nên
    kế hoạch phải có các cổng GUI; máy xa làm rơi --gui-binary thì thiếu cổng và không đạt.
    """
    problems = []
    events = [line.rstrip("\r") for line in text.splitlines() if line.lstrip("﻿").startswith("VERIFY-")]
    events = [line.lstrip("﻿") for line in events]
    expected = plan_names(artefacts, gui, platform_name)
    if not events:
        return ["no VERIFY- lines at all: the remote run never started or its output was lost"], ""

    begins = [line for line in events if line.startswith("VERIFY-BEGIN ")]
    if len(begins) != 1 or events[0] != begins[0]:
        problems.append(f"expected exactly one VERIFY-BEGIN as the first event, found {len(begins)}")
    else:
        fields = dict(item.split("=", 1) for item in begins[0].split()[1:] if "=" in item)
        if fields.get("platform") != platform_name:
            problems.append(f"platform is {fields.get('platform')!r}, expected {platform_name!r}")
        if fields.get("token") != token:
            problems.append("token mismatch: the transcript belongs to another run")

    if long_mode and not any(line.startswith("VERIFY-INFO ") and " mode=long" in f" {line} " for line in events):
        problems.append("the run was asked for --long but VERIFY-INFO does not say mode=long")

    plans = [line for line in events if line.startswith("VERIFY-PLAN ")]
    if len(plans) != 1:
        problems.append(f"expected exactly one VERIFY-PLAN, found {len(plans)}")
    elif plans[0].split()[1:] != expected:
        got = plans[0].split()[1:]
        missing = [name for name in expected if name not in got]
        extra = [name for name in got if name not in expected]
        problems.append(f"plan differs from the expected plan (missing: {missing or '-'}, extra: {extra or '-'})")

    results = []
    for line in events:
        if line.startswith("VERIFY-RESULT "):
            match = RESULT_LINE.match(line)
            if not match:
                problems.append(f"malformed result line: {line}")
                continue
            results.append((match.group(1), match.group(2), match.group(4)))
        elif not line.startswith(("VERIFY-BEGIN ", "VERIFY-INFO ", "VERIFY-PLAN ", "VERIFY-SUMMARY ",
                                  "VERIFY-END ")):
            problems.append(f"unknown event: {line}")

    names = [name for name, _, _ in results]
    if names != expected:
        missing = [name for name in expected if name not in names]
        extra = [name for name in names if name not in expected]
        problems.append(f"results do not match the plan (missing: {missing or '-'}, extra: {extra or '-'}, "
                        f"count {len(names)} of {len(expected)})")
    counts = {status: 0 for status in STATUSES}
    for name, status, reason in results:
        counts[status] += 1
        if status == "FAIL":
            problems.append(f"{name} FAILED: {reason}")
        elif status == "SKIP" and platform_name not in ALLOWED_SKIPS.get(name, ()):
            problems.append(f"{name} was skipped on {platform_name}, which is not allowed: {reason}")

    summaries = [line for line in events if line.startswith("VERIFY-SUMMARY ")]
    if len(summaries) != 1 or not SUMMARY_LINE.match(summaries[0]):
        problems.append(f"expected exactly one well-formed VERIFY-SUMMARY, found {len(summaries)}")
    else:
        numbers = SUMMARY_LINE.match(summaries[0]).groups()
        reported = dict(zip(STATUSES, map(int, numbers)))
        if reported != counts:
            problems.append(f"summary {reported} does not match the result lines {counts}")
        if reported["FAIL"]:
            problems.append(f"summary reports {reported['FAIL']} failure(s)")

    if events[-1] != f"VERIFY-END {token}":
        problems.append("the transcript does not end with VERIFY-END and the run token (cut short?)")
    if sum(1 for line in events if line.startswith("VERIFY-END ")) != 1:
        problems.append("expected exactly one VERIFY-END")

    skipped = [name for name, status, _ in results if status == "SKIP"]
    summary = (f"{counts['PASS']} passed, {counts['FAIL']} failed, {counts['SKIP']} skipped"
               + (f" ({', '.join(skipped)})" if skipped else ""))
    return problems, summary


def validate_main(args):
    if not args.platform or not args.token:
        print("--validate needs --platform and --token", file=sys.stderr)
        return 2
    try:
        text = Path(args.validate).read_text(encoding="utf-8", errors="replace")
    except OSError as error:
        print(f"VALIDATE {args.platform} FAIL: cannot read transcript: {error}")
        return 1
    problems, summary = validate_transcript(text, args.platform, args.token, args.expect_artefacts, args.long,
                                            args.expect_gui)
    if problems:
        print(f"VALIDATE {args.platform} FAIL: {summary}")
        for problem in problems:
            print(f"  - {problem}")
        return 1
    print(f"VALIDATE {args.platform} OK: {summary}")
    return 0


def main(argv=None):
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=str(HERE.parents[1]), help="tree to check (default: this checkout)")
    parser.add_argument("--only", action="append", help="run only this check (repeatable)")
    parser.add_argument("--artefacts", action="append", help="built file or directory to scan for build paths")
    parser.add_argument("--platform", choices=PLATFORMS, help="platform label (default: detected)")
    parser.add_argument("--token", help="run token echoed in VERIFY-BEGIN and VERIFY-END")
    parser.add_argument("--validate", metavar="TRANSCRIPT", help="validate a saved transcript instead of running")
    parser.add_argument("--expect-artefacts", action="store_true",
                        help="with --validate: the run must include build-path-artefacts")
    parser.add_argument("--gui-binary",
                        help="CrossDesk build for the gui-smoke-fuzz and release-smoke gates (macOS or Windows)")
    parser.add_argument("--expect-gui", action="store_true",
                        help="with --validate: the run must include the GUI gates")
    parser.add_argument("--list", action="store_true", help="list the checks and their bug classes")
    parser.add_argument("--long", action="store_true",
                        help="run seeded C++ tests with many more seeds; with --validate: require mode=long")
    args = parser.parse_args(argv)
    if args.validate:
        return validate_main(args)
    if args.list:
        for name in plan_names(True, True):
            print(f"{bug_class(name):>2}  {name}")
        return 0
    if args.only and len(set(args.only)) != len(args.only):
        print("duplicate --only names", file=sys.stderr)
        return 2
    if not shutil.which("git") and not os.environ.get("CROSSDESK_VERIFY_COMMIT"):
        print("note: git not found; commit label will be 'unknown'", file=sys.stderr)
    return run_all(args)


if __name__ == "__main__":
    sys.exit(main())
