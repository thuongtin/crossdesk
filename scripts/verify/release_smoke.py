#!/usr/bin/env python3
"""Smoke phát hành: hai bản CrossDesk kiểm thử trên cùng máy nối với nhau qua IP LAN.

Bên host phát màn hình tổng hợp (khung NV12 sinh trong bộ nhớ, không chụp màn hình thật) và ghi lại
input nhận được thay vì tiêm vào hệ điều hành; bên điều khiển kết nối bằng IP trực tiếp, gửi từng vòng
kịch bản chuột và phím (mỗi vòng một phím và một vị trí click riêng), rồi trao đổi một chuỗi văn bản
qua clipboard với host theo cả hai chiều. Clipboard của cả hai bản là clipboard trong bộ nhớ của hồ sơ
kiểm thử, không phải clipboard thật. Lượt chạy đạt khi:
  - bên điều khiển giải mã được ít nhất --min-frames khung liền nhau đúng kích thước đã cấu hình;
  - bên điều khiển thu vùng hình còn một nửa thì khung giải mã nhỏ theo, trả vùng hình về thì khung về cỡ gốc;
  - bên điều khiển bấm tab màn hình 2 thì nhận khung của màn hình 2; khi một viewer khác (giả lập) đưa host
    về màn hình 1 thì tab tự đi theo và nhận khung của màn hình 1;
  - bên điều khiển bật "Match my screen" thì màn hình của host đổi sang chế độ vừa cửa sổ, tắt thì về chế độ cũ;
  - host khởi động với một màn hình đang kẹt ở chế độ mà "lần chạy trước bị kill" để lại và tự trả nó về; sau khi
    bên điều khiển rời đi lúc màn hình đang bị đổi, host lại trả nó về và bản ghi khôi phục trên đĩa thành rỗng;
  - host ghi nhận đủ một vòng input theo đúng thứ tự;
  - các vết gõ tiếng Việt (vietnamese_typing.py) phát trước vòng input tới host đủ và đúng thứ tự, dựng lại đúng
    câu mẫu và không để phím nào bị giữ;
  - chuỗi clipboard đi từ điều khiển sang host và chuỗi trả lời đi từ host về điều khiển;
  - mỗi app tự thoát với mã 0 trong EXIT_GRACE giây sau báo cáo cuối của chính nó.

Mỗi bản chạy trong CROSSDESK_TEST_PROFILE riêng (thư mục tạm 0700), nên không chạm CrossDesk đã
cài, cấu hình, ID thiết bị, Keychain hay service của nó. Host chỉ nghe trên một IP LAN, cổng ngẫu
nhiên, mật khẩu ngẫu nhiên không ghi ra đâu ngoài tệp cấu hình 0600 trong hồ sơ tạm (bị xoá cuối
lượt); script không in IP, cổng hay mật khẩu. Cả hai bản có hạn giờ trong app và hạn giờ cứng ở đây;
dù lượt chạy hỏng thế nào, mọi tiến trình đã khởi động đều bị dừng và hồ sơ tạm bị xoá. Hồ sơ nằm
trong một thư mục con mới của --work-root (hoặc của thư mục tạm hệ thống); chỉ thư mục con đó bị xoá.

macOS từ chối chạy khi tường lửa ứng dụng bật (bản dev chưa ký sẽ bật hộp thoại cho phép kết nối
vào). Windows chụp danh sách rule tường lửa gắn với đúng đường dẫn exe và tiến trình hộp thoại
tường lửa trước và sau lượt chạy: rule mới cho exe này bị xoá (chỉ rule đó) và lượt chạy hỏng. Script
không bao giờ thêm, sửa hay tắt rule hoặc cấu hình tường lửa.

Hai vai cùng một bản build thì bên điều khiển phải gửi chuột và phím bằng khung nhị phân (libs/wire/include/
input_frame.h), không phải JSON. --host-binary cho host chạy một bản build khác, ví dụ bản phát hành trước:
khi đó hai bên tự thoả thuận cách mã hoá và báo cáo cho biết đã dùng cách nào. Đổi chỗ hai đường dẫn để
thử chiều ngược lại.

--binary nhận bản dev (file thực thi cạnh các thư viện của nó) hoặc file thực thi trong một bundle
.app đã ký: bundle được chép nguyên bằng ditto cho từng vai, nên chữ ký vẫn đúng.
--report ghi báo cáo JSON cho cổng phát hành (scripts/release/check_conformance.py); báo cáo không
chứa IP, cổng, mật khẩu hay chuỗi clipboard, và mọi dòng lỗi in ra cũng đã được che các giá trị đó.

Dòng kết quả: "RELEASE-SMOKE PASS <vai>: ...", "RELEASE-SMOKE FAIL <vai>: ...", cuối cùng là
"RELEASE-SMOKE OK" khi đạt. Ví dụ:
  python3 scripts/verify/release_smoke.py --binary build/macosx/arm64/release/crossdesk
  python scripts/verify/release_smoke.py --binary build/windows/x64/release/crossdesk.exe
  python3 scripts/verify/release_smoke.py --binary <CrossDesk.app>/Contents/MacOS/CrossDesk \
      --report dist/gate/release-smoke/macos.json --version 1.7.12-3-20261214
"""

from __future__ import annotations

import argparse
import contextlib
import json
import os
import re
import secrets
import shutil
import signal
import socket
import string
import subprocess
import sys
import tempfile
import time
import traceback
from pathlib import Path

# python -I không đưa thư mục của script vào sys.path; thêm ở cuối để không che module chuẩn.
sys.path.append(str(Path(__file__).resolve().parent))
import vietnamese_typing  # noqa: E402

CONFIG_FILE = "release-smoke.conf"
REPORT_FILE = "smoke-report.json"
CHANGED_DISPLAYS_FILE = "display_mode_recovery.json"
# Tên và dạng bản ghi của host 1.7.13 trở về trước (lượt chạy với bản đã phát hành).
OLD_CHANGED_DISPLAYS_FILE = "changed_displays.json"
ROLES = ("host", "controller")
FINAL_STATES = ("passed", "failed", "timeout")
# Màn hình tổng hợp: 1280x720 chia hết cho 16 nên mọi encoder nhận nguyên khung, không cắt lề.
WIDTH, HEIGHT, FPS = 1280, 720, 15
MIN_FRAMES = 60
# Hạn giờ trong app (giây); script cho thêm HARD_MARGIN rồi giết.
APP_DEADLINE = 90
HARD_MARGIN = 30
# Host phải mở listener trong chừng này giây thì mới khởi động bên điều khiển.
HOST_LISTEN_LIMIT = 40
EXIT_GRACE = 15
POLL_SECONDS = 0.5
ALNUM = string.ascii_letters + string.digits
# Dòng cho thấy app đã chết hoặc hỏng bộ nhớ (cùng bộ với fuzzer GUI).
FATAL_PATTERNS = re.compile(
    r"\[critical\]|panicked at|libc\+\+abi|terminating due to uncaught exception|Assertion failed"
    r"|Segmentation fault|EXC_BAD_ACCESS|SIGSEGV|SIGABRT|AddressSanitizer|UndefinedBehaviorSanitizer"
    r"|runtime error: ")
PROCESS_NAMES = {"host": "CrossDeskSmokeHost", "controller": "CrossDeskSmokeController"}
# Cổng của host: dưới dải cổng tạm (49152 trở lên trên Windows và macOS), để hệ điều hành không cấp chính
# cổng này cho một kết nối ra ngoài giữa lúc script kiểm và lúc app bind.
PORT_RANGE = (20000, 49152)
PORT_TRIES = 64
# Địa chỉ TEST-NET-1 (RFC 5737): connect UDP tới đây chỉ chọn tuyến, không gửi gói nào.
ROUTE_PROBE = ("192.0.2.1", 9)
REPORT_FORMAT = 1
# Trường của báo cáo app được chép sang báo cáo phát hành (không trường nào chứa IP hay chuỗi clipboard).
REPORT_KEYS = ("state", "failure", "listening", "connected", "frames", "frame_width", "frame_height", "frames_ok",
               "resized_width", "resized_height", "resize_ok", "switch_ok", "follow_ok",
               "match_ok", "recover_ok", "restore_ok", "input_events", "input_ok", "input_rounds",
               "input_frame_version", "typing_steps", "typing_events", "typing_ok", "clipboard_sent", "clipboard_ok",
               "elapsed_ms")
# Bước mà app bỏ qua khi bản ở đầu kia chưa hỗ trợ (xem skipped_step_problems).
SKIPPABLE_STEPS = {"controller": ("switch_ok", "follow_ok", "match_ok"), "host": ("restore_ok",)}
PLATFORM_NAMES = {"darwin": "macos", "win32": "windows"}
# Hằng riêng (không đọc thẳng os.name trong main) để test chạy được nhánh kiểm tường lửa sau lượt chạy trên
# mọi máy, với hai hàm PowerShell được giả lập.
CHECK_WINDOWS_FIREWALL = os.name == "nt"
IPV4_TEXT = re.compile(r"(?<![\d.])(?:\d{1,3}\.){3}\d{1,3}(?![\d.])")


class SmokeFailure(Exception):
    """Lượt chạy không thể bắt đầu hoặc không đạt; thông điệp không chứa IP, cổng hay mật khẩu."""


class SmokeStopped(SmokeFailure):
    """Script bị dừng giữa lượt chạy: cổng verify quá giờ, hạn giờ cứng của script phát hành, ssh rớt."""


# SIGTERM: cổng verify quá giờ. SIGBREAK: CTRL_BREAK trên Windows. SIGALRM: hạn giờ cứng của
# build_macos.sh (perl alarm rồi exec, nên tín hiệu tới thẳng script này). SIGHUP: phiên ssh rớt.
STOP_SIGNALS = ("SIGTERM", "SIGBREAK", "SIGALRM", "SIGHUP")


def stop_on_signals():
    """Tín hiệu dừng thành SmokeStopped, để các khối finally dừng app, kiểm tường lửa và xoá hồ sơ.

    Chỉ tín hiệu đầu tiên được ném; tín hiệu lặp lại bị bỏ qua để không cắt ngang việc dọn dẹp.
    """
    numbers = [getattr(signal, name) for name in STOP_SIGNALS if hasattr(signal, name)]

    def stop(number, frame):
        for other in numbers:
            signal.signal(other, signal.SIG_IGN)
        raise SmokeStopped(f"stopped by {signal.Signals(number).name} before the run finished")

    for number in numbers:
        signal.signal(number, stop)


def scrub(text, hidden):
    """Che các giá trị bí mật đã biết và mọi chuỗi trông như IPv4 trong một dòng sắp in ra."""
    for value in hidden:
        if value:
            text = text.replace(str(value), "<hidden>")
    return IPV4_TEXT.sub("<ip>", text)


def lan_address():
    """IPv4 của giao diện mang tuyến mặc định; None khi máy không có tuyến LAN nào."""
    with contextlib.suppress(OSError), socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.connect(ROUTE_PROBE)
        address = probe.getsockname()[0]
        if address and not address.startswith(("127.", "169.254.", "0.")):
            return address
    return None


def free_port(candidates=None):
    """Một cổng trong PORT_RANGE đang trống cho cả TCP lẫn UDP trên mọi địa chỉ IPv4.

    Cổng được bốc ngẫu nhiên, không xin cổng tạm của TCP rồi thử UDP: Windows cấp cổng tạm TCP gần như
    liền nhau, còn Hyper-V và WSL giữ từng khối vài trăm cổng UDP trong dải cổng tạm, nên cả loạt cổng
    xin được có thể cùng rơi vào một khối bị giữ. Kiểm bằng bind lên 0.0.0.0 chứ không lên IP LAN: Windows
    cho bind IP:cổng khi một dịch vụ khác đang giữ 0.0.0.0:cổng (ví dụ cổng UDP của VPN), và app test sẽ
    giành gói của dịch vụ đó trong lúc chạy. Socket kiểm chỉ bind rồi đóng ngay, không listen.
    """
    if candidates is None:
        candidates = secrets.SystemRandom().sample(range(*PORT_RANGE), PORT_TRIES)
    for port in candidates:
        try:
            with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as tcp, \
                    socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
                tcp.bind(("0.0.0.0", port))
                udp.bind(("0.0.0.0", port))
        except OSError:
            continue
        return port
    raise SmokeFailure("no port free for both TCP and UDP")


def random_text(length):
    return "".join(secrets.choice(ALNUM) for _ in range(length))


def clipboard_tokens():
    """Hai chuỗi ngẫu nhiên, chuỗi này không là tiền tố của chuỗi kia (app từ chối cặp như vậy)."""
    while True:
        to_host, to_controller = random_text(24), random_text(24)
        if not to_host.startswith(to_controller) and not to_controller.startswith(to_host):
            return to_host, to_controller


def config_text(role, address, port, password, tokens, min_frames, deadline):
    values = {
        "role": role, "address": address, "port": port, "password": password,
        "width": WIDTH, "height": HEIGHT, "fps": FPS, "min_frames": min_frames,
        "clipboard_to_host": tokens[0], "clipboard_to_controller": tokens[1], "deadline_seconds": deadline,
    }
    return "".join(f"{key}={value}\n" for key, value in values.items())


def make_profile(root, config):
    """Hồ sơ kiểm thử 0700: báo hiệu trỏ vào cổng discard (không ra mạng), bật IP trực tiếp."""
    root = Path(root)
    root.mkdir(mode=0o700, parents=True)
    os.chmod(root, 0o700)
    cache = root / "cache"
    cache.mkdir(mode=0o700)
    settings = {
        "enable_self_hosted": "true", "signal_server_host": "127.0.0.1", "signal_server_port": "9",
        "enable_ip_direct": "true", "enable_daemon": "false", "enable_autostart": "false", "language": "1",
    }
    lines = ["[Settings]"] + [f"{key} = {value}" for key, value in settings.items()]
    (cache / "config.ini").write_text("\n".join(lines) + "\n", encoding="utf-8")
    descriptor = os.open(root / CONFIG_FILE, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(descriptor, "w", encoding="ascii", newline="\n") as handle:
        handle.write(config)
    return root


# Cùng SDDL với PrivateSecurityDescriptor của app (apps/desktop/src/common/private_file.cpp).
WINDOWS_PRIVATE_FILE_SCRIPT = """$ErrorActionPreference = 'Stop'
$sid = [System.Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$acl = New-Object System.Security.AccessControl.FileSecurity
$acl.SetSecurityDescriptorSddlForm("O:${{sid}}D:P(A;;FA;;;${{sid}})", 'Owner, Access')
[System.IO.File]::SetAccessControl({target}, $acl)
"""


def own_like_the_app(path):
    """Đặt chủ sở hữu và DACL của tệp như khi app tự ghi: chỉ người dùng hiện tại.

    Tệp do Python tạo bằng token quản trị thuộc nhóm Administrators khi script chạy từ PowerShell (build phát
    hành), nhưng thuộc người dùng khi chạy từ Git Bash (verify_local.sh). App không đọc tệp loại đầu.
    """
    result = powershell(WINDOWS_PRIVATE_FILE_SCRIPT.format(target=powershell_quoted(path)), timeout=60)
    if result.returncode != 0:
        raise SmokeFailure("setup: cannot make the record of changed displays private: "
                           + result.stderr.strip()[:300])


def leave_changed_display(profile):
    """Để lại bản ghi của một lần chạy bị kill giữa phiên: màn hình 1 của host đã đổi và chưa được trả.

    Màn hình tổng hợp của host khởi động ở đúng chế độ đó (SyntheticDisplays, left_over), nên host không đọc
    bản ghi này thì khung hình không bao giờ ra cỡ gốc.
    """
    changed = [WIDTH * 4 // 5, HEIGHT]
    records = {
        CHANGED_DISPLAYS_FILE: {"version": 1, "displays": {"synthetic-1": {
            "original": [WIDTH, HEIGHT], "applied": changed, "screen": [0, 0, 0, 0]}}},
        OLD_CHANGED_DISPLAYS_FILE: {"version": 1, "changed_to": [[changed]], "displays": [
            {"display_key": "synthetic-1", "width": WIDTH, "height": HEIGHT}]},
    }
    for name, record in records.items():
        path = profile / "cache" / name
        descriptor = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(descriptor, "w", encoding="ascii") as handle:
            json.dump(record, handle)
        if sys.platform == "win32":
            own_like_the_app(path)


def unrestored_displays(profile):
    """Vấn đề của bản ghi khôi phục sau khi host đã thoát; None khi mọi màn hình đã được trả.

    Bản hiện tại xoá bản ghi khi trả xong màn hình cuối; bản cũ để lại một bản ghi rỗng. Host chỉ biết một
    trong hai tệp, tệp kia giữ nguyên như lúc đặt vào, nên chỉ cần một tệp cho thấy đã trả xong.
    """
    try:
        record = json.loads((profile / "cache" / CHANGED_DISPLAYS_FILE).read_text(encoding="utf-8"))
        kept = len(record["displays"])
    except FileNotFoundError:
        return None
    except (OSError, ValueError, KeyError, TypeError) as error:
        return f"host: the record of changed displays is unreadable ({type(error).__name__})"
    with contextlib.suppress(OSError, ValueError, KeyError, TypeError):
        old = json.loads((profile / "cache" / OLD_CHANGED_DISPLAYS_FILE).read_text(encoding="utf-8"))
        if old["displays"] == []:
            return None
    return f"host: the record still lists {kept} changed display(s) after the session" if kept else None


def macos_firewall_on():
    """True khi tường lửa ứng dụng macOS bật (State 1 hoặc 2), None khi không đọc được."""
    try:
        output = subprocess.run(["/usr/libexec/ApplicationFirewall/socketfilterfw", "--getglobalstate"],
                                capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL).stdout
    except (OSError, subprocess.TimeoutExpired):
        return None
    match = re.search(r"State = (\d)", output)
    return None if match is None else match.group(1) != "0"


def macos_frontmost_pid():
    """PID của app đang đứng trước trên macOS; None khi không đọc được."""
    with contextlib.suppress(OSError, subprocess.TimeoutExpired):
        front = subprocess.run(["lsappinfo", "front"], capture_output=True, text=True, timeout=10,
                               stdin=subprocess.DEVNULL).stdout.strip()
        if front:
            info = subprocess.run(["lsappinfo", "info", "-only", "pid", front], capture_output=True, text=True,
                                  timeout=10, stdin=subprocess.DEVNULL).stdout
            match = re.search(r'"pid"\s*=\s*(\d+)', info)
            if match:
                return int(match.group(1))
    return None


# Hộp thoại tường lửa của Windows là rundll32 FirewallControlPanel.dll,ShowNotificationDialog. Chính
# tiến trình PowerShell này mang mẫu đó trong dòng lệnh (-Command), nên phải loại $PID ra.
WINDOWS_FIREWALL_SCRIPT = r"""
$ErrorActionPreference = 'Stop'
$target = [IO.Path]::GetFullPath({target})
$rules = @(Get-NetFirewallApplicationFilter -PolicyStore ActiveStore | Where-Object {{
  $_.Program -and ([Environment]::ExpandEnvironmentVariables($_.Program) -ieq $target) }} |
  Get-NetFirewallRule | ForEach-Object {{ [pscustomobject]@{{ name = $_.Name; direction = "$($_.Direction)";
  action = "$($_.Action)" }} }})
$dialogs = @(Get-CimInstance Win32_Process | Where-Object {{ $_.ProcessId -ne $PID -and
  $_.CommandLine -match 'FirewallControlPanel|ShowNotificationDialog' }} | ForEach-Object {{ [int]$_.ProcessId }})
$profiles = @(Get-NetFirewallProfile | ForEach-Object {{ [pscustomobject]@{{ name = "$($_.Name)";
  enabled = [bool]$_.Enabled }} }})
[pscustomobject]@{{ rules = $rules; dialogs = $dialogs; profiles = $profiles }} | ConvertTo-Json -Depth 4 -Compress
"""


def windows_foreground_pid():
    """PID sở hữu cửa sổ foreground trên Windows; None khi không có (session 0) hoặc không đọc được."""
    try:
        import ctypes
        from ctypes import wintypes
        user32 = ctypes.WinDLL("user32")
        user32.GetForegroundWindow.restype = wintypes.HWND
        user32.GetWindowThreadProcessId.argtypes = (wintypes.HWND, ctypes.POINTER(wintypes.DWORD))
        window = user32.GetForegroundWindow()
        if not window:
            return None
        pid = wintypes.DWORD()
        user32.GetWindowThreadProcessId(window, ctypes.byref(pid))
        return pid.value or None
    except (OSError, AttributeError):
        return None


def frontmost_pid():
    if sys.platform == "darwin":
        return macos_frontmost_pid()
    if sys.platform == "win32":
        return windows_foreground_pid()
    return None


def app_bundle(binary):
    """Bundle .app chứa binary (<X>.app/Contents/MacOS/<exe>); None với bản dev."""
    macos = Path(binary).parent
    if macos.name == "MacOS" and macos.parent.name == "Contents" and macos.parent.parent.suffix == ".app":
        return macos.parent.parent
    return None


def powershell_quoted(text):
    """Chuỗi trong nháy đơn của PowerShell; PowerShell coi cả các dấu nháy cong là dấu đóng chuỗi."""
    return "'" + re.sub("(['\u2018\u2019\u201a\u201b])", r"\1\1", str(text)) + "'"


def powershell(script, timeout=180):
    return subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass",
                           "-Command", script], capture_output=True, text=True, errors="replace",
                          timeout=timeout, stdin=subprocess.DEVNULL)


def windows_firewall_snapshot(binary):
    """Rule tường lửa gắn với đúng đường dẫn exe, tiến trình hộp thoại tường lửa và trạng thái profile."""
    result = powershell(WINDOWS_FIREWALL_SCRIPT.format(target=powershell_quoted(binary)))
    if result.returncode != 0:
        raise SmokeFailure("cannot read the Windows firewall rules: " + result.stderr.strip()[:300])
    data = json.loads(result.stdout or "{}")
    rules = data.get("rules") or []
    return {"rules": {rule["name"]: rule for rule in (rules if isinstance(rules, list) else [rules])},
            "dialogs": set(data.get("dialogs") or []), "profiles": data.get("profiles") or []}


def windows_firewall_changes(binary, before):
    """So với ảnh chụp trước lượt chạy; xoá đúng rule mới của exe này rồi trả về danh sách vấn đề."""
    after = windows_firewall_snapshot(binary)
    problems = []
    new_rules = sorted(set(after["rules"]) - set(before["rules"]))
    for name in new_rules:
        rule = after["rules"][name]
        removed = powershell("Remove-NetFirewallRule -Name " + powershell_quoted(name), timeout=60)
        outcome = "removed" if removed.returncode == 0 else "could not remove it"
        problems.append(f"Windows created a firewall rule for the test exe ({rule['direction']} "
                        f"{rule['action']}); {outcome}")
    new_dialogs = after["dialogs"] - before["dialogs"]
    if new_dialogs:
        problems.append(f"{len(new_dialogs)} firewall prompt process(es) appeared during the run")
    return problems


class Instance:
    """Một bản CrossDesk kiểm thử chạy trong hồ sơ riêng; stdout, stderr và log nằm dưới out."""

    def __init__(self, role, binary, profile, work, out):
        self.role = role
        self.profile = Path(profile)
        self.out = Path(out) / role
        self.out.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ)
        env["CROSSDESK_TEST_PROFILE"] = str(profile)
        options = {}
        if os.name == "nt":
            info = subprocess.STARTUPINFO()
            info.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            info.wShowWindow = 4  # SW_SHOWNOACTIVATE: hiện cửa sổ mà không lấy focus.
            options = {"startupinfo": info, "creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
            command, cwd = [str(binary)], str(Path(binary).parent)
        elif app_bundle(binary) is not None:
            # Bundle đã ký: chép nguyên bằng ditto (giữ chữ ký, symlink của framework) rồi chạy file thực
            # thi bên trong bản chép. Hardened Runtime bỏ qua DYLD_LIBRARY_PATH; rpath của bundle tự tìm
            # Frameworks. Đường dẫn nằm dưới thư mục làm việc, nên kill_launched_from vẫn nhắm đúng.
            bundle = app_bundle(binary)
            copy = Path(work) / f"{PROCESS_NAMES[role]}.app"
            try:
                subprocess.run(["ditto", str(bundle), str(copy)], check=True, capture_output=True, timeout=300,
                               stdin=subprocess.DEVNULL)
            except (OSError, subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
                raise SmokeFailure(f"cannot copy the app bundle for the {role}: {error}") from error
            options = {"start_new_session": True}
            command, cwd = [str(copy / Path(binary).relative_to(bundle))], str(work)
        else:
            # Bản sao mang tên riêng cho từng vai: dễ nhận trong ps, và kill_launched_from của cổng
            # chỉ nhắm vào thư mục làm việc này, không bao giờ trúng CrossDesk đã cài.
            copy = Path(work) / PROCESS_NAMES[role]
            shutil.copy2(binary, copy)
            env["DYLD_LIBRARY_PATH"] = str(Path(binary).parent)
            options = {"start_new_session": True}
            command, cwd = [str(copy)], str(work)
        with open(self.out / "stdout.txt", "wb") as stdout, open(self.out / "stderr.txt", "wb") as stderr:
            self.process = subprocess.Popen(command, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=stdout,
                                            stderr=stderr, **options)

    def report(self):
        with contextlib.suppress(OSError, ValueError):
            return json.loads((self.profile / REPORT_FILE).read_text(encoding="utf-8"))
        return None

    def exit_status(self):
        code = self.process.poll()
        if code is None:
            return None
        return f"killed by signal {-code}" if code < 0 else f"exit code {code}"

    def stop(self):
        if self.process.poll() is None:
            with contextlib.suppress(OSError):
                self.process.kill()
            with contextlib.suppress(subprocess.TimeoutExpired):
                self.process.wait(timeout=10)

    def keep_logs(self):
        with contextlib.suppress(OSError):
            for name in (REPORT_FILE, vietnamese_typing.LOG_FILE):
                if (self.profile / name).is_file():
                    shutil.copy2(self.profile / name, self.out / name)
            if (self.profile / "logs").is_dir():
                shutil.copytree(self.profile / "logs", self.out / "app-logs", dirs_exist_ok=True)

    def fatal_lines(self):
        found = []
        for path in [self.out / "stdout.txt", self.out / "stderr.txt", *sorted(self.out.glob("app-logs/**/*"))]:
            with contextlib.suppress(OSError):
                if path.is_file():
                    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
                        if FATAL_PATTERNS.search(line):
                            found.append(f"{path.name}: {line.strip()[:200]}")
        return found


def describe(report):
    """Tóm tắt báo cáo của một bên, không chứa IP, cổng hay chuỗi clipboard."""
    if report is None:
        return "no report"
    if report.get("role") == "host":
        return (f"listening {report.get('listening')}, controller connected {report.get('connected')}, "
                f"{report.get('input_events')} input events, script complete {report.get('input_ok')}, "
                f"{report.get('typing_events')} typed events, Vietnamese text correct {report.get('typing_ok')}, "
                f"clipboard reply {report.get('clipboard_ok')} after {report.get('clipboard_sent')} copies, display "
                f"left by a killed run restored {report.get('recover_ok')}, display restored after the session "
                f"{report.get('restore_ok')}")
    encoding = {None: "", 0: " as JSON"}.get(report.get("input_frame_version"), " as binary frames")
    return (f"connected {report.get('connected')}, {report.get('frames')} frames at "
            f"{report.get('frame_width')}x{report.get('frame_height')}, resized to "
            f"{report.get('resized_width')}x{report.get('resized_height')} and back {report.get('resize_ok')}, "
            f"switched display {report.get('switch_ok')}, followed the host back {report.get('follow_ok')}, "
            f"host display matched to the window {report.get('match_ok')}, "
            f"{report.get('input_rounds')} input "
            f"rounds{encoding}, clipboard round trip {report.get('clipboard_ok')} after {report.get('clipboard_sent')} copies")


def wait_for(instances, predicate, timeout, focus_pids, reported_at=None, alive_at=None):
    """Chờ tới khi predicate(reports) đúng; kiểm app không thoát sớm và không giành focus.

    Có reported_at thì ghi vào đó thời điểm đầu tiên thấy báo cáo cuối của từng bên. Có alive_at thì ghi vào
    đó lần cuối thấy từng bên còn chạy, để bước kiểm thoát biết bên xong trước có còn chạy quá hạn của nó
    trong lúc bên kia chưa xong hay không.
    """
    deadline = time.monotonic() + timeout
    while True:
        reports = {role: instance.report() for role, instance in instances.items()}
        if reported_at is not None:
            now = time.monotonic()
            for role, report in reports.items():
                if (report or {}).get("state") in FINAL_STATES:
                    reported_at.setdefault(role, now)
        if predicate(reports):
            return reports
        for role, instance in instances.items():
            checked = time.monotonic()
            status = instance.exit_status()
            report = reports[role]
            if status is not None and (report is None or report.get("state") not in FINAL_STATES):
                raise SmokeFailure(f"{role} exited before finishing ({status}); last report: {describe(report)}")
            if status is None and alive_at is not None:
                alive_at[role] = checked
        if focus_pids is not None:
            front = frontmost_pid()
            if front is not None and front in focus_pids():
                raise SmokeFailure("a test instance became the frontmost app (focus stolen)")
        if time.monotonic() >= deadline:
            return reports
        time.sleep(POLL_SECONDS)


def await_exits(instances, grace, reported_at=None, alive_at=None):
    """Chờ app tự thoát sau báo cáo cuối; trả về vấn đề của bên còn chạy hoặc thoát không sạch.

    Báo cáo "passed" chỉ nói driver đã xong việc. App crash lúc tắt (giải phóng thiết bị, đóng phiên)
    hay treo tới mức phải giết vẫn là bản phát hành hỏng, nên mã thoát khác 0 cũng làm trượt lượt chạy.
    Mỗi bên có grace giây tính từ lúc thấy báo cáo cuối của chính nó (reported_at; thiếu thì tính từ bây
    giờ). Bên điều khiển thường xong trước, host còn chờ nó ngắt phiên; tính chung từ báo cáo sau cùng thì
    bên xong trước được thêm cả quãng chờ đó.
    Một bên chỉ bị tính là treo khi đã thấy nó còn chạy lúc hạn đã qua, kể cả lần thấy trong lúc chờ bên
    kia (alive_at). Thời điểm thấy nó đã thoát thì không dùng: lần hỏi đó có thể rơi sau hạn dù app thoát
    trước hạn. Sai số vì nhịp hỏi vì vậy chỉ nghiêng về phía cho đạt, tối đa một POLL_SECONDS.
    """
    start = time.monotonic()
    limits = {role: (reported_at or {}).get(role, start) + grace for role in instances}
    alive = dict(alive_at or {})
    statuses = {}
    while len(statuses) < len(instances):
        for role, instance in instances.items():
            if role not in statuses:
                checked = time.monotonic()
                status = instance.exit_status()
                if status is None:
                    alive[role] = checked
                if status is not None or checked >= limits[role]:
                    statuses[role] = status
        if len(statuses) < len(instances):
            time.sleep(POLL_SECONDS)
    problems = []
    for role in instances:
        status = statuses[role]
        if status is None or alive.get(role, float("-inf")) >= limits[role]:
            problems.append(f"{role}: still running {grace}s after its final report")
        elif status != "exit code 0":
            problems.append(f"{role}: {status} after its final report")
    return problems


def input_encoding_problems(controller, same_build):
    """Hai bản cùng build mà vẫn gửi JSON nghĩa là capability không tới nơi; bản cũ không ghi trường này."""
    if same_build and controller is not None and controller.get("input_frame_version") == 0:
        return ["controller: sent mouse and keyboard as JSON to a host of the same build"]
    return []


def skipped_step_problems(reports, same_build):
    """App bỏ qua bước mà host bản cũ không hỗ trợ và vẫn đạt; hai bản cùng build thì bước nào cũng phải chạy."""
    if not same_build:
        return []
    return [f"{role}: passed without the {step} step against the same build"
            for role, steps in SKIPPABLE_STEPS.items() if (reports.get(role) or {}).get("state") == "passed"
            for step in steps if reports[role].get(step) is not True]


def check_typing(items, log):
    """(đạt hay không, vấn đề) của vết gõ mà cả hai bên đều biết phát và ghi."""
    if not log.is_file():
        return False, ["typing: the host wrote no typing log"]
    problems = vietnamese_typing.check_log(items, log.read_text(encoding="utf-8", errors="replace"),
                                           windows=sys.platform == "win32")
    return not problems, problems


def run(binary, work, out, min_frames, deadline, host_binary=None):
    """Một lượt smoke; trả về (báo cáo theo vai, danh sách vấn đề đã che bí mật).

    Ném SmokeFailure khi lượt chạy không bắt đầu được hoặc một bên thoát giữa chừng.
    """
    address = lan_address()
    if address is None:
        raise SmokeFailure("no LAN IPv4 address with a route on this machine")
    port = free_port()
    password = random_text(6)
    tokens = clipboard_tokens()
    hidden = (address, password, *tokens)
    same_build = host_binary is None
    instances = {}
    typing_seed = vietnamese_typing.new_seed()
    typing_items = vietnamese_typing.scenarios(typing_seed)

    def focus_pids():
        return {instance.process.pid for instance in instances.values()}

    try:
        for role in ROLES:
            profile = make_profile(Path(work) / f"{role}-profile",
                                   config_text(role, address, port, password, tokens, min_frames, deadline))
            if role == "host":
                leave_changed_display(profile)
            role_work = Path(work) / role
            role_work.mkdir(mode=0o700)
            if role == "controller":
                # Bên điều khiển chỉ khởi động khi host đã mở listener (hoặc đã báo lỗi).
                reports = wait_for(instances, lambda found: (found["host"] or {}).get("listening")
                                   or (found["host"] or {}).get("state") in FINAL_STATES,
                                   HOST_LISTEN_LIMIT, focus_pids)
                host = reports["host"] or {}
                if not host.get("listening"):
                    raise SmokeFailure(f"host never listened ({host.get('failure') or 'no failure reported'}); "
                                       f"last report: {describe(reports['host'])}")
                # Bản cũ không biết vết gõ: nhật ký input của nó đầy giữa chừng nên không còn nhận ra vòng
                # input nào. Host ghi được nhật ký gõ thì luôn báo typing_events, kể cả khi còn là 0.
                if same_build or "typing_events" in host:
                    (profile / vietnamese_typing.TRACE_FILE).write_bytes(
                        vietnamese_typing.trace_text(typing_items).encode("ascii"))
            instances[role] = Instance(role, host_binary if role == "host" and host_binary else binary,
                                       profile, role_work, out)
        reported_at, alive_at = {}, {}
        reports = wait_for(instances, lambda found: all((report or {}).get("state") in FINAL_STATES
                                                        for report in found.values()),
                           deadline + HARD_MARGIN, focus_pids, reported_at, alive_at)
        # Hai bên đã xong thì app phải tự thoát sạch (driver đặt exit_); bên nào chưa xong thì vấn đề
        # trạng thái bên dưới đã đủ, không chờ thêm.
        exit_problems = []
        if all((report or {}).get("state") in FINAL_STATES for report in reports.values()):
            exit_problems = await_exits(instances, EXIT_GRACE, reported_at, alive_at)
    finally:
        for instance in instances.values():
            instance.stop()
            instance.keep_logs()
    problems = []
    for role, instance in instances.items():
        report = reports[role]
        if report is None or report.get("state") != "passed":
            state = "no report" if report is None else report.get("state")
            failure = "" if report is None else report.get("failure")
            problems.append(f"{role}: {state} {failure}".rstrip() + f"; {describe(report)}")
        problems += [f"{role}: fatal log line {line}" for line in instance.fatal_lines()]
    problems += exit_problems + input_encoding_problems(reports.get("controller"), same_build)
    problems += skipped_step_problems(reports, same_build)
    # Host bản cũ chưa có bản ghi màn hình đã đổi, nên chỉ kiểm khi hai bên cùng build.
    if same_build and (reports["host"] or {}).get("state") == "passed":
        kept = unrestored_displays(instances["host"].profile)
        problems += [kept] if kept else []
    played = same_build or all(key in (reports.get(role) or {})
                               for role, key in (("host", "typing_events"), ("controller", "typing_steps")))
    typing_ok, typing_problems = check_typing(
        typing_items, Path(work) / "host-profile" / vietnamese_typing.LOG_FILE) if played else (None, [])
    if reports.get("host") is not None:
        reports["host"]["typing_ok"] = typing_ok
    problems += [f"{problem} ({vietnamese_typing.SEED_VARIABLE}={typing_seed})" for problem in typing_problems]
    return reports, [scrub(problem, hidden) for problem in problems]


def build_report(version, min_frames, reports, problems, firewall_checked):
    """Báo cáo JSON cho cổng phát hành; chỉ chứa số đếm và cờ, không có IP, cổng hay bí mật."""
    controller = reports.get("controller") or {}
    host = reports.get("host") or {}
    return {
        "format": REPORT_FORMAT, "platform": PLATFORM_NAMES.get(sys.platform, sys.platform), "version": version,
        "ok": not problems, "skipped": False, "error": problems[0] if problems else "",
        "width": WIDTH, "height": HEIGHT, "min_frames": min_frames,
        "frames": controller.get("frames"), "frame_width": controller.get("frame_width"),
        "frame_height": controller.get("frame_height"), "resize_ok": controller.get("resize_ok"),
        "switch_ok": controller.get("switch_ok"), "follow_ok": controller.get("follow_ok"),
        "match_ok": controller.get("match_ok"),
        "recover_ok": host.get("recover_ok"), "restore_ok": host.get("restore_ok"),
        "input_ok": host.get("input_ok"), "typing_ok": host.get("typing_ok"),
        "clipboard_to_host_ok": host.get("clipboard_ok"), "clipboard_round_trip_ok": controller.get("clipboard_ok"),
        "firewall_checked": firewall_checked, "problems": problems,
        "host": {key: host.get(key) for key in REPORT_KEYS},
        "controller": {key: controller.get(key) for key in REPORT_KEYS},
    }


def write_report(path, report):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp")
    temporary.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    os.replace(temporary, path)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--binary", required=True, help="CrossDesk binary to test (dev build or bundle binary)")
    parser.add_argument("--host-binary", help="run the host role from this other build (default: --binary)")
    parser.add_argument("--out", help="directory for reports and logs (default: a new temporary directory)")
    parser.add_argument("--work-root", help="parent directory for the profiles and binary copies; the run creates "
                        "its own child there and removes only that child")
    parser.add_argument("--min-frames", type=int, default=MIN_FRAMES)
    parser.add_argument("--deadline", type=int, default=APP_DEADLINE, help="in-app time limit in seconds")
    parser.add_argument("--report", help="write the JSON report for the release gate here")
    parser.add_argument("--version", default="", help="app version the report is for (with or without the v)")
    args = parser.parse_args(argv)
    version = args.version[1:] if args.version.startswith("v") else args.version
    binary = Path(args.binary).resolve()
    host_binary = Path(args.host_binary).resolve() if args.host_binary else None
    binaries = [item for item in (binary, host_binary) if item]
    problems = []
    reports = {}
    firewall_checked = False
    out = work = created_parent = None
    stop_on_signals()
    try:
        for item in binaries:
            if not item.is_file():
                raise SmokeFailure(f"setup: no binary at {item}")
        if sys.platform not in PLATFORM_NAMES:
            raise SmokeFailure(f"setup: the synthetic screen and input exist on macOS and Windows only, "
                               f"not {sys.platform}")
        out = Path(args.out) if args.out else Path(tempfile.mkdtemp(prefix="crossdesk-release-smoke-"))
        out.mkdir(parents=True, exist_ok=True)
        # --work-root có thể đã chứa thứ khác: lượt chạy chỉ xoá thư mục con do chính nó tạo (mkdtemp, 0700).
        # Đổi sang đường dẫn tuyệt đối trước: Python 3.9-3.11 trả về đường dẫn tương đối khi dir tương đối,
        # còn app từ chối hồ sơ kiểm thử có đường dẫn tương đối.
        parent = Path(os.path.abspath(args.work_root)) if args.work_root else None
        if parent is not None and not parent.exists():
            parent.mkdir(parents=True)
            created_parent = parent
        work = Path(tempfile.mkdtemp(prefix="crossdesk-release-work-", dir=parent))
        if sys.platform == "darwin" and macos_firewall_on() is not False:
            raise SmokeFailure("refused: the macOS application firewall is on (or unreadable); an unsigned "
                               "test build listening on the LAN would raise its allow-incoming dialog")
        firewall_before = ({item: windows_firewall_snapshot(item) for item in binaries}
                           if CHECK_WINDOWS_FIREWALL else None)
        try:
            reports, problems = run(binary, work, out, args.min_frames, args.deadline,
                                    **({"host_binary": host_binary} if host_binary else {}))
        finally:
            # Kiểm sau lượt chạy cả khi lượt chạy hỏng hay bị dừng: rule mới phải được gỡ trong mọi trường hợp.
            if firewall_before is not None:
                firewall_checked = True
                for item, before in firewall_before.items():
                    try:
                        problems += windows_firewall_changes(item, before)
                    except (SmokeFailure, OSError, subprocess.TimeoutExpired, ValueError) as error:
                        problems.append(f"cannot check the firewall after the run: {error}")
                        firewall_checked = False
            elif sys.platform == "darwin":
                firewall_checked = True
    except SmokeFailure as error:
        # Lý do lượt chạy dừng đứng đầu (thành trường error của báo cáo), trước vấn đề tường lửa mà khối
        # finally ở trên đã thêm.
        problems.insert(0, scrub(str(error), ()))
    except Exception as error:
        # Lỗi ngoài dự kiến vẫn phải thành báo cáo trượt có lý do; báo cáo vắng sẽ bị đọc thành "không chạy".
        problems.insert(0, scrub(f"unexpected {type(error).__name__}: {error}", ()))
        print(scrub(traceback.format_exc(), ()), file=sys.stderr, flush=True)
    finally:
        if work is not None:
            shutil.rmtree(work, ignore_errors=True)
        if created_parent is not None:
            with contextlib.suppress(OSError):
                created_parent.rmdir()
    if args.report:
        write_report(args.report, build_report(version, args.min_frames, reports, problems, firewall_checked))
    if problems:
        for problem in problems:
            print(f"RELEASE-SMOKE FAIL {problem}", flush=True)
        if out is not None:
            print(f"RELEASE-SMOKE logs kept in {out}", flush=True)
        return 1
    for role in ROLES:
        print(f"RELEASE-SMOKE PASS {role}: {describe(reports[role])}", flush=True)
    if not args.out:
        shutil.rmtree(out, ignore_errors=True)
    print("RELEASE-SMOKE OK", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
