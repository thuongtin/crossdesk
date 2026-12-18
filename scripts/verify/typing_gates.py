"""Cổng lớp 24: chữ có dấu gõ ở máy này tới máy kia thành chữ khác, mất dấu, nhân đôi hoặc để lại phím bị giữ.

Bộ gõ tiếng Việt không chỉ bấm phím: nó xoá lùi rồi gửi chữ đã ghép bằng phím packet (Windows) hay sự kiện mang
chuỗi Unicode (macOS). Mỗi cổng ở đây chạy mã thật của một chặng:

- `packet-key-text`: phím packet ghép lại thành chữ đúng một lần, và chữ đi tới host bằng đường nào.
- `remote-text-cancel`: phiên đóng hay nối lại khi host đang gõ thì phần chữ còn lại không được hiện ra.
- `macos-typed-text`: lớp bắt phím macOS nhận ra chữ của bộ gõ. Sự kiện được dựng trong bộ nhớ, không gửi đi đâu.
- `linux-x11-typing`: host X11 gõ chữ vào một cửa sổ. Đây là chỗ duy nhất có gõ thật, nên nó chạy trong namespace
  riêng với Xvfb do chính cổng mở: không mạng, /tmp/.X11-unix trống, không với tới màn hình nào khác của máy.

Chặng Windows nằm trong `windows-key-injection` (input_gates.py), cả đường đi nằm trong release-smoke
(vietnamese_typing.py). Module được `regression_gates.py` nhập ở cuối tệp để cổng đăng ký vào GATES.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import input_gates
import regression_gates as gates
from regression_gates import Skip, gate

APP = "apps/desktop/src"
PACKET_TEST = "apps/desktop/tests/packet_key_text_test.cpp"
CANCEL_TEST = "apps/desktop/tests/remote_text_cancel_test.cpp"
DISPATCHER = f"{APP}/gui/features/input/remote_input_dispatcher.cpp"
PACKET_INCLUDES = (f"{APP}/platform/common/input", f"{APP}/gui/features/input")
# packet_key_text_test giữ nội dung cờ; hai chỗ nối nó vào app thì chỉ có kiểm tra tĩnh, cùng dạng input_gates.WIRING.
COMMITTED_TEXT_WIRING = (
    (input_gates.PEER_EVENTS, input_gates.ADVERTISE,
     "a Mac that asks for key events must still say that it types composed text",
     r"if \(\*key_events && legacy_ime_hint\) AskForKeyEvents\(info\);"),
    (input_gates.PEER_DATA, input_gates.RECEIVE,
     "the controller must route composed text by both capabilities of the host",
     # An upstream Mac host that sends prefers_ime_keys also takes committed text.
     r"props->text_input_supported_ =\s*TakesCommittedText\(remote_action\.i\)"
     r"(?: \|\| remote_action\.prefers_ime_keys\.has_value\(\))?;"),
)
MACOS_TYPING_TESTS = (
    ("macos_typed_text_test.cpp", "macos_typed_text_test passed", ()),
)
X11_TEST = "apps/desktop/tests/linux_x11_typing_test.cpp"
X11_MARKER = "linux_x11_typing_test passed"
X11_INCLUDES = tuple(f"{APP}/{item}" for item in (
    "platform/linux/input", "platform/linux/input/keyboard", "platform/linux", "platform/linux/common", "platform",
    "platform/common/input", "common", "device_controller", "log")) + ("libs/wire/include",)
X11_LIBRARIES = ("-lX11", "-lXtst", "-lXi", "-lxkbcommon", "-lpthread")
X11_HEADERS = ("X11/extensions/XTest.h", "X11/extensions/XInput2.h", "xkbcommon/xkbcommon.h", "dbus/dbus.h")
NAMESPACE = ("unshare", "--user", "--map-root-user", "--mount", "--net", "--pid", "--fork", "--mount-proc")
# $1 là thư mục làm việc, $2 là binary của test. Mount tmpfs hỏng thì dừng: khi đó còn thấy socket X của máy.
PRIVATE_DISPLAY = r"""
set -u
mkdir -p /tmp/.X11-unix && mount -t tmpfs -o mode=1777 tmpfs /tmp/.X11-unix || exit 90
cd "$1" || exit 90
exec 5> display
Xvfb -displayfd 5 -screen 0 1280x800x24 -nolisten tcp > xvfb.log 2>&1 &
for _ in $(seq 100); do [ -s display ] && break; sleep 0.1; done
number="$(cat display)"
[ -n "$number" ] || { echo "Xvfb did not start" >&2; head -5 xvfb.log >&2; exit 91; }
env -i PATH="$PATH" LANG=C.UTF-8 XDG_SESSION_TYPE=x11 XDG_RUNTIME_DIR="$1" DISPLAY=":$number" \
    CROSSDESK_TEST_XVFB=":$number" timeout 120 "$2"
status=$?
kill %1
exit "$status"
"""


def pkg_config_includes(package):
    """Thư mục include của một gói dev, theo pkg-config."""
    found = subprocess.run(["pkg-config", "--cflags-only-I", package], capture_output=True, text=True)
    return [Path(item[2:]) for item in found.stdout.split() if item.startswith("-I")]


def missing_for_x11(compiler):
    """Những thứ máy Linux còn thiếu để chạy test gõ X11."""
    missing = [tool for tool in ("Xvfb", "unshare", "pkg-config") if not shutil.which(tool)]
    if missing or not compiler:
        return missing or ["a C++ compiler"]
    includes = [f"-I{path}" for path in pkg_config_includes("dbus-1")]
    probe = subprocess.run([compiler, "-x", "c++", "-fsyntax-only", *includes, "-"], capture_output=True, text=True,
                           input="".join(f"#include <{header}>\n" for header in X11_HEADERS))
    return [] if probe.returncode == 0 else ["the X11, xkbcommon and dbus development headers"]


@gate("packet-key-text", 24)
def gate_packet_key_text(context):
    return input_gates.pattern_problems(context.root, COMMITTED_TEXT_WIRING) or input_gates.run_wire_test(
        context.root, PACKET_TEST, "packet_key_text_test passed", includes=PACKET_INCLUDES)


@gate("remote-text-cancel", 24)
def gate_remote_text_cancel(context):
    return input_gates.run_wire_test(context.root, CANCEL_TEST, "remote_text_cancel_test passed",
                                     extra=(DISPATCHER,), includes=(f"{APP}/gui/features/input",))


@gate("macos-typed-text", 24)
def gate_macos_typed_text(context):
    if sys.platform != "darwin":
        raise Skip("builds the key events of an input method with Quartz")
    return input_gates.run_key_tests(
        context.root, MACOS_TYPING_TESTS, [Path(f"{APP}/platform/macos/input")],
        ["-framework", "ApplicationServices", "-framework", "Carbon", "-framework", "IOKit"])


@gate("linux-x11-typing", 24)
def gate_linux_x11_typing(context):
    if not sys.platform.startswith("linux"):
        raise Skip("types into a window on a private X server")
    compiler = gates.find_cxx()
    missing = missing_for_x11(compiler)
    if missing:
        raise Skip(f"needs {', '.join(missing)}")
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-x11-") as directory:
        binary = Path(directory) / "typing"
        includes = [context.root / item for item in X11_INCLUDES] + pkg_config_includes("dbus-1")
        error = gates.compile_cxx(compiler, [context.root / X11_TEST], binary, includes, libraries=X11_LIBRARIES)
        if error:
            return [f"cannot build {X11_TEST}: {error}"]
        result = subprocess.run([*NAMESPACE, "bash", "-c", PRIVATE_DISPLAY, "private-display", directory, str(binary)],
                                capture_output=True, text=True, errors="replace", timeout=180, stdin=subprocess.DEVNULL)
    if result.returncode == 0 and X11_MARKER in result.stdout.splitlines():
        return []
    lines = [line for line in result.stdout.splitlines() if line.startswith("FAIL")]
    return lines[:10] or [f"{X11_TEST}: exit {result.returncode}: {result.stderr.strip()[:300]}"]
