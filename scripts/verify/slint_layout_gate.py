#!/usr/bin/env python3
"""Cổng lớp 4 (giao diện lệch, tràn, bị cắt): biên dịch giao diện Slint thật rồi chạy các test bố cục.

Các test bố cục dựng cửa sổ chính bằng renderer phần mềm, không mở cửa sổ nào, rồi dò pixel ở mọi
ngôn ngữ và mọi mức scale. Cổng không đi qua xmake: cấu hình xmake cần submodule minirtc mà bản sao
tạm của prove_regressions.py không có, nên cổng gọi thẳng slint-compiler của package Slint mà xmake
đã cài, với đúng các cờ của rule `apps/desktop/xmake/rules/slint.lua`, rồi biên dịch bằng `c++`.

Các test chủ yếu ngủ chờ frame (Settle ngủ thật 16ms mỗi frame), nên cổng tách mỗi test thành một
tiến trình cho từng cấu hình màn hình và chạy song song; cả cổng xong trong khoảng hai phút thay vì
mười phút.

Chỉ chạy trên macOS. Máy Windows và WSL của bộ kiểm tra không có package Slint dựng cho trình biên
dịch mà bộ kiểm tra dùng (g++ của WinLibs, XMAKE_GLOBALDIR riêng trên WSL), nên được phép SKIP.
"""

from __future__ import annotations

import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import regression_gates as gates

UI_ENTRY = "apps/desktop/src/gui/ui/crossdesk_ui.slint"
SLINT_RULE = "apps/desktop/xmake/rules/slint.lua"
OPTIONS_LUA = "apps/desktop/xmake/options.lua"
SLINT_REQUIRE = re.compile(r'add_requires\("slint ([0-9][0-9.]*)"')
# Cờ của slint-compiler phải trùng với rule xmake, không thì test kiểm một giao diện khác bản build.
COMPILER_FLAGS = ["--style", "fluent-light", "--embed-resources=embed-files", "--cpp-namespace", "crossdesk::ui"]
GENERATED_SPLIT = 4
TEST_INCLUDES = ["apps/desktop/src/gui", "apps/desktop/src/gui/assets/fonts", "apps/desktop/src/gui/assets/localization",
                 "apps/desktop/src/network/lan", "libs/wake/include"]
TEST_SUPPORT = "apps/desktop/tests/slint_layout_test_support.h"
DISPLAY_CASE = re.compile(r'\{"([^"\s]+)",\s*[0-9.]+f,')
# Mỗi dòng: tên test trong apps/desktop/tests, dòng phải có trong stdout khi đạt, biến môi trường chọn
# một cấu hình màn hình (None: chạy một tiến trình cho mọi cấu hình).
LAYOUT_TESTS = [
    ("slint_password_dialog_layout_test",
     "Connection prompts keep one grid, mask passwords and handle Enter/Esc at every scale and language.",
     "CROSSDESK_PASSWORD_DIALOG_DISPLAY"),
    ("slint_main_window_layout_test", "Main window labels fit their boxes at every scale and language.",
     "CROSSDESK_MAIN_WINDOW_DISPLAY"),
    ("slint_settings_layout_test",
     "Settings row buttons fit and center at every scale and language, and Escape still closes Settings "
     "after a click on them.",
     "CROSSDESK_SETTINGS_DISPLAY"),
    ("slint_wake_dialog_layout_test",
     "The wake dialog and the Wake menu item fit and take Enter, Esc and Tab at every scale and language.",
     "CROSSDESK_WAKE_DIALOG_DISPLAY"),
    ("slint_popup_render_test", "Slint popup rendering and local input passed.", None),
    ("slint_ui_smoke_test", "Slint UI smoke test passed.", None),
]
TEST_TIMEOUT = 900
DETAIL_LINES = 20


def pinned_version(root):
    match = SLINT_REQUIRE.search(gates.read_text(root, OPTIONS_LUA))
    return match.group(1) if match else None


def find_slint_package(version):
    """Thư mục cài package Slint của xmake: CROSSDESK_SLINT_PACKAGE, rồi XMAKE_GLOBALDIR, rồi ~/.xmake."""
    library = "libslint_cpp.dylib" if sys.platform == "darwin" else "libslint_cpp.so"

    def complete(path):
        return all((path / item).is_file()
                   for item in ("bin/slint-compiler", "include/slint/slint.h", f"lib/{library}"))

    configured = os.environ.get("CROSSDESK_SLINT_PACKAGE")
    if configured:
        return Path(configured) if complete(Path(configured)) else None
    roots = [Path.home() / ".xmake"]
    if os.environ.get("XMAKE_GLOBALDIR"):
        roots.insert(0, Path(os.environ["XMAKE_GLOBALDIR"]) / ".xmake")
    for base in roots:
        found = [path for path in sorted((base / "packages" / "s" / "slint" / version).glob("*")) if complete(path)]
        if found:
            return found[0]
    return None


def run(command, cwd, timeout, env=None):
    return subprocess.run(command, cwd=cwd, capture_output=True, text=True, errors="replace", timeout=timeout,
                          stdin=subprocess.DEVNULL, env=env)


def tail(text, count=DETAIL_LINES):
    lines = text.strip().splitlines()
    return lines if len(lines) <= count else [f"... {len(lines) - count} lines omitted ..."] + lines[-count:]


def generate_ui(root, package, work):
    """Sinh header và các tệp .cpp của giao diện; trả về (danh sách .cpp, lỗi hoặc None)."""
    header = work / "crossdesk_ui.h"
    sources = [work / f"crossdesk_ui_{index}.cpp" for index in range(1, GENERATED_SPLIT + 1)]
    command = [str(package / "bin" / "slint-compiler"), str(root / UI_ENTRY), "-f", "cpp", "-o", str(header)]
    command += COMPILER_FLAGS
    for source in sources:
        command += ["--cpp-file", str(source)]
    result = run(command, root, 600)
    if result.returncode != 0:
        # slint-compiler in rất nhiều dòng "info"; chỉ giữ dòng lỗi.
        errors = [line for line in (result.stderr + result.stdout).splitlines() if "error" in line.lower()]
        return sources, "\n".join(errors[:DETAIL_LINES]) or f"slint-compiler exited {result.returncode}"
    return sources, None


def compile_object(compiler, source, includes):
    output = source.with_suffix(".o")
    command = [compiler, "-std=c++20", "-O0", "-w", "-c", str(source), "-o", str(output)]
    command += [f"-I{path}" for path in includes]
    result = run(command, source.parent, 900)
    return output, (None if result.returncode == 0 else "\n".join(tail(result.stderr or result.stdout)))


def build_test(compiler, root, package, work, objects, name):
    output = work / name
    command = [compiler, "-std=c++20", "-O0", "-w", str(root / "apps" / "desktop" / "tests" / f"{name}.cpp")]
    command += [str(item) for item in objects]
    command += [f"-I{path}" for path in [work, package / "include" / "slint", package / "include"]]
    command += [f"-I{root / item}" for item in TEST_INCLUDES]
    # Header của libs/wake đọc hồ sơ JSON; thiếu package này thì chỉ test hộp thoại đánh thức lỗi biên dịch.
    json_include = gates.find_nlohmann_include()
    if json_include:
        command += ["-isystem", str(json_include)]
    command += [f"-L{package / 'lib'}", "-lslint_cpp", f"-Wl,-rpath,{package / 'lib'}", "-o", str(output)]
    if sys.platform == "darwin":
        command += ["-framework", "CoreFoundation"]
    result = run(command, work, 900)
    return None if result.returncode == 0 else "\n".join(tail(result.stderr or result.stdout))


def shards(displays):
    """Các lượt chạy (test, dòng thành công, nhãn, biến môi trường) của mọi test bố cục."""
    for name, marker, display_env in LAYOUT_TESTS:
        if display_env is None:
            yield name, marker, name, {}
            continue
        for display in displays:
            yield name, marker, f"{name}[{display}]", {display_env: display}


def run_test(work, shard):
    """Chạy một lượt test bố cục; trả về (thời gian, danh sách vấn đề)."""
    name, marker, label, extra = shard
    started = time.monotonic()
    # Bỏ biến CROSSDESK_* của người gọi (ví dụ một bộ lọc màn hình còn sót) để mỗi lượt chạy đủ phần của nó.
    env = {key: value for key, value in os.environ.items() if not key.startswith("CROSSDESK_")}
    env.update(extra)
    try:
        result = run([str(work / name)], work, TEST_TIMEOUT, env)
    except subprocess.TimeoutExpired:
        return time.monotonic() - started, [f"{label}: timed out after {TEST_TIMEOUT}s"]
    seconds = time.monotonic() - started
    if result.returncode != 0:
        return seconds, [f"{label}: exit {result.returncode}"] + tail(result.stdout + result.stderr)
    if marker not in result.stdout.splitlines():
        return seconds, [f"{label}: exit 0 but the success line is missing"] + tail(result.stdout + result.stderr)
    return seconds, []


@gates.gate("slint-layout", 4)
def gate_slint_layout(context):
    """Biên dịch crossdesk_ui.slint thật và chạy các test bố cục Slint ở mọi ngôn ngữ, mọi mức scale."""
    if sys.platform != "darwin":
        raise gates.Skip("Slint layout tests run on macOS only: this machine has no Slint package for the "
                         "verify compiler")
    root = context.root
    rule = gates.read_text(root, SLINT_RULE)
    problems = [f"{SLINT_RULE} no longer passes {flag} to slint-compiler; update scripts/verify/slint_layout_gate.py"
                for flag in COMPILER_FLAGS if f'"{flag}"' not in rule]
    version = pinned_version(root)
    if not version:
        return problems + [f"{OPTIONS_LUA}: found no add_requires(\"slint <version>\"); update this gate"]
    package = find_slint_package(version)
    if not package:
        return problems + [f"Slint {version} package not found in the xmake cache; build CrossDesk once with "
                           f"xmake or set CROSSDESK_SLINT_PACKAGE"]
    compiler = gates.find_cxx()
    if not compiler:
        return problems + ["no C++ compiler found (set CXX)"]
    missing = [name for name, _, _ in LAYOUT_TESTS if not (root / "apps/desktop/tests" / f"{name}.cpp").is_file()]
    if missing:
        return problems + [f"missing test source apps/desktop/tests/{name}.cpp" for name in missing]
    displays = DISPLAY_CASE.findall(gates.read_text(root, TEST_SUPPORT))
    if not displays:
        return problems + [f"{TEST_SUPPORT}: found no display cases; the parser in this gate is out of date"]
    plan = list(shards(displays))

    with tempfile.TemporaryDirectory(prefix="crossdesk-slint-layout-") as temp:
        work = Path(temp)
        sources, error = generate_ui(root, package, work)
        if error:
            return problems + [f"slint-compiler failed on {UI_ENTRY}"] + error.splitlines()
        includes = [work, package / "include" / "slint", package / "include"]
        with concurrent.futures.ThreadPoolExecutor(max_workers=len(plan)) as pool:
            compiled = list(pool.map(lambda source: compile_object(compiler, source, includes), sources))
            errors = [error for _, error in compiled if error]
            if errors:
                return problems + ["compiling the generated UI failed"] + errors[0].splitlines()
            objects = [output for output, _ in compiled]
            builds = list(pool.map(lambda entry: build_test(compiler, root, package, work, objects, entry[0]),
                                   LAYOUT_TESTS))
            for (name, _, _), error in zip(LAYOUT_TESTS, builds):
                if error:
                    problems += [f"{name}: build failed"] + error.splitlines()
            if any(builds):
                return problems
            outcomes = list(pool.map(lambda shard: run_test(work, shard), plan))
    for name, _, _ in LAYOUT_TESTS:
        results = [outcome for shard, outcome in zip(plan, outcomes) if shard[0] == name]
        failures = [line for _, lines in results for line in lines]
        problems += failures
        if not failures:
            longest = max(seconds for seconds, _ in results)
            context.note(f"{name}: {len(results)} run(s) passed, longest {longest:.0f}s")
    context.note(f"Slint {version}; displays {' '.join(displays)}; generated UI compiled with -O0")
    return problems
