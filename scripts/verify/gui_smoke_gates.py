"""Cổng lớp 14: bản build chạy để kiểm thử đụng vào CrossDesk đã cài trên cùng máy, hoặc hỏng UI mà không ai biết.

Chủ máy điều khiển Mac Studio và máy Windows từ xa qua chính CrossDesk đã cài, nên bản build kiểm thử
chạy song song (fuzzer GUI, smoke phát hành hai phiên bản) không được dùng chung khoá một phiên bản,
socket kích hoạt, cấu hình, ID thiết bị, Keychain/Credential Manager, mục đăng nhập, service hay
daemon với nó, và không được giành focus. Biến CROSSDESK_TEST_PROFILE (common/test_profile.h) tách
hết các thứ đó; test C++ test_profile_test kiểm phần đọc biến, còn cổng tĩnh ở đây kiểm từng chỗ nối
dây: gỡ một chốt bất kỳ (một hàm đường dẫn, một hàm kho mật khẩu, lời gọi khởi động service...) là
cổng báo lỗi, vì lỗi kiểu đó chỉ hiện ra khi đã ghi đè dữ liệu thật của chủ máy.

Cổng gui-smoke-fuzz chạy scripts/verify/gui_smoke_fuzz.py trên bản build vừa dựng (chỉ khi
run_checks.py nhận --gui-binary, như verify_local.sh mac --gui hay --windows-gui) với seed và ngôn ngữ
cố định: macOS qua AX kèm ảnh cửa sổ thật, Windows qua UI Automation kèm ảnh do chính app dựng.

Cổng gui-window-capture luôn là SKIP: ảnh cửa sổ thật trên Windows cần một phiên desktop có người
đăng nhập, còn lượt verify qua ssh chạy trong session 0. Cách chạy tay nằm ở docs/VERIFY.md, mục
"Chưa phủ"; run_checks.py in nó thành SKIPPED, không bao giờ tính là đạt.

Cổng win-activation-guard biên dịch và chạy test win_test_activation_guard_test trên Windows: cửa sổ
của bản build kiểm thử không được tự lấy foreground (bản macOS là mac_test_activation_guard.mm). Máy
khác SKIP vì hook CBT chỉ có trên Windows.

Cổng slint-expand-action giữ lỗi a11y mà fuzzer tìm ra: phần tử khai accessible-expandable nhưng
thiếu accessible-action-expand thì UI Automation chỉ thấy mẫu ExpandCollapse, và Expand không mở gì.

Module được `regression_gates.py` nhập ở cuối tệp để các cổng đăng ký vào GATES.
"""

from __future__ import annotations

import contextlib
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
from pathlib import Path

from regression_gates import gate

APP = "apps/desktop/src"
MAIN = f"{APP}/app/main.cpp"
GUI_APPLICATION = f"{APP}/gui/application/gui_application.cpp"
PORTABLE_SERVICE = f"{APP}/platform/windows/gui/application/portable_service_integration.cpp"
ACTIVATION_GUARD_TEST = "apps/desktop/tests/win_test_activation_guard_test.cpp"

# Mỗi dòng: tệp, điều phải đúng (in ra khi hỏng), regex phải khớp ít nhất một lần.
REQUIRED = [
    (MAIN, "main() rejects a bad or misused CROSSDESK_TEST_PROFILE before anything else",
     r"int main\(int argc, char\* argv\[\]\) \{\s*(?://[^\n]*\n\s*)*"
     r"if \(const auto& profile = crossdesk::platform::CurrentTestProfile\(\); profile\.requested\) \{\s*"
     r"if \(!profile\.active\(\)\) \{[^{}]*return 2;\s*\}\s*if \(argc > 1\) \{[^{}]*return 2;"),
    (MAIN, "a test profile never enables the daemon", r"IsEnableDaemon\(\) && !test_profile;"),
    (f"{APP}/platform/single_instance.h", "the single-instance lock is named after the test profile",
     r"explicit SingleInstanceGuard\(std::string application = InstanceApplication\(\)\);"),
    (f"{APP}/platform/instance_activation.h", "the activation socket is named after the test profile",
     r"explicit InstanceActivationReceiver\(std::string application = InstanceApplication\(\)\);"),
    (f"{APP}/platform/instance_activation.h", "activation requests go to the test profile's socket",
     r"const std::string& application = InstanceApplication\(\)\);"),
    (GUI_APPLICATION, "a test build never asks the release feed",
     r"if \(platform::TestProfileActive\(\)\) update_checker_->Stop\(\);"),
    (GUI_APPLICATION, "a test build never creates the updater",
     r"if \(!platform::TestProfileActive\(\)\)\s*updater_ = std::make_unique<updater::Controller>"),
    (GUI_APPLICATION, "a test build on macOS installs the activation guard",
     r"if \(platform::TestProfileActive\(\)\) \{[^{}]*SuppressAppActivationForTestProfile\(\);"),
    (f"{APP}/platform/macos/gui/runtime/mac_test_activation_guard.mm",
     "the activation guard ignores activateIgnoringOtherApps:",
     r"Replace\(app, @selector\(activateIgnoringOtherApps:\), reinterpret_cast<IMP>\(IgnoreActivateFlag\)\)"),
    (f"{APP}/platform/macos/gui/runtime/mac_test_activation_guard.mm",
     "the activation guard keeps the app an accessory",
     r"Replace\(app, @selector\(setActivationPolicy:\), reinterpret_cast<IMP>\(ForceAccessoryPolicy\)\)"),
    (f"{APP}/platform/macos/gui/runtime/mac_permission_runtime.mm",
     "a test build never resets the installed app's privacy grants",
     r"StartMacPermissionMigration\(bool retry\) \{\s*(?://[^\n]*\n\s*)*if \(platform::TestProfileActive\(\)\) return;"),
    (f"{APP}/platform/macos/credential_store.mm", "a test build never opens the Keychain",
     r"PrepareMacKeychain\([^)]*\) \{\s*(?://[^\n]*\n\s*)*if \(platform::TestProfileActive\(\)\) return false;"),
    (f"{APP}/platform/windows/service/autostart_control.cpp", "a test build never arms the machine service",
     r"return platform::kAutostartRequiresElevation && !platform::TestProfileActive\(\);"),
    (f"{APP}/platform/windows/service/autostart_state.cpp", "a test build reports its own service state",
     r"IsServiceAutostartEnabled\(\) \{\s*(?://[^\n]*\n\s*)*if \(platform::TestProfileActive\(\)\) return false;"),
    (f"{APP}/autostart/autostart.cpp", "a test build never migrates the real login item",
     r"return platform::TestProfileActive\(\) \|\| platform::MigrateLegacyAutostart\(app_name\);"),
    (GUI_APPLICATION, "a test build on Windows installs the activation guard or stops",
     r"if \(platform::TestProfileActive\(\) && !SuppressWindowActivationForTestProfile\(\)\) \{\s*LOG_ERROR\([^;]*\);\s*return -1;"),
    (f"{APP}/platform/windows/gui/runtime/win_test_activation_guard.h",
     "the Windows activation guard cancels programmatic activation",
     r"if \(code == HCBT_ACTIVATE\) \{[^{}]*if \(activation == nullptr \|\| !activation->fMouse\) return 1;"),
    (PORTABLE_SERVICE, "a portable test build never compares or repairs the machine service",
     r"portable_service_prompt_checked_ = true;\s*(?://[^\n]*\n\s*)*if \(platform::TestProfileActive\(\)\) return;"),
    (PORTABLE_SERVICE, "a portable test build never installs the machine service",
     r"StartPortableWindowsServiceInstall\(\) \{\s*(?://[^\n]*\n\s*)*if \(platform::TestProfileActive\(\)\) return;"),
    (GUI_APPLICATION, "a portable test build hides the service settings in the main window",
     r"ui_->main->set_portable_service_settings_visible\(!platform::TestProfileActive\(\)\);"),
    (GUI_APPLICATION, "a portable test build hides the service settings in DeskHub",
     r"ui_->wall->set_portable_service_settings_visible\(!platform::TestProfileActive\(\)\);"),
    (GUI_APPLICATION, "only a test build polls for rendered frame requests",
     r"if \(platform::TestProfileActive\(\)\) test_frame_export::Poll\(ui_->main->window\(\), ui_->wall->window\(\)\);"),
    (f"{APP}/gui/features/settings/settings_manager.cpp",
     "a first launch applies config.ini (language and the rest) before it saves the defaults",
     r"int SettingsManager::Load\(\) \{\s*(?://[^\n]*\n\s*)*LoadPreferences\(\);"),
    (f"{APP}/gui/runtime/test_frame_export.cpp", "frame export does nothing without an active test profile",
     r"void Poll\([^)]*\) \{\s*(?://[^\n]*\n\s*)*const auto& profile = platform::CurrentTestProfile\(\);\s*"
     r"if \(!profile\.active\(\)\) return;"),
]

# Mỗi lời gọi khớp regex thứ hai phải đứng ngay sau điều kiện ở regex thứ ba (có thể xuống dòng).
EVERY_CALL = [
    (MAIN, "the Windows service is never started for a test profile", r"TryStartManagedWindowsService\(\);",
     r"if \(!test_profile\)"),
    (MAIN, "the runtime daemon is never initialised for a test profile", r"runtime_daemon\.Initialize\(",
     r"if \(!test_profile\)"),
]

# Mỗi định nghĩa hàm khớp regex thứ hai phải mở đầu thân hàm bằng câu lệnh khớp regex thứ ba. Trong
# regex thứ ba, {name} là nhóm đầu tiên của tên hàm và {kind} là thư mục con tương ứng trong hồ sơ. Thân
# hàm chỉ "return false" (nền tảng không có kho mật khẩu) không đụng gì và được bỏ qua.
FIRST_STATEMENT = [
    *[(path, "{} returns the test profile directory",
       r"std::filesystem::path (?:PathManager::)?Get(Config|Cache|Log)Path\([^)]*\) \{",
       r'if \(auto path = (?:platform::)?TestProfilePath\("{kind}"\); !path\.empty\(\)\) return path;')
      for path in (f"{APP}/platform/macos/path_backend.cpp", f"{APP}/platform/windows/path_backend.cpp",
                   f"{APP}/platform/linux/path_backend.cpp", f"{APP}/path_manager/path_manager.cpp")],
    *[(path, "credential_store::{} uses the in-memory test store",
       r"\nbool (Load|Save|Remove)\(Purpose[^)]*\) \{",
       r"(?:if \(value\.text\.empty\(\)[^;]*;\s*)?if \(platform::TestProfileActive\(\)\) return test_store::{name}\(")
      for path in (f"{APP}/common/credential_store.cpp", f"{APP}/platform/macos/credential_store.mm")],
    (f"{APP}/autostart/autostart.cpp", "{} keeps the login entry in memory",
     r"\nbool (EnableAutostart|DisableAutostart|IsAutostartEnabled)\([^)]*\) \{",
     r"if \(platform::TestProfileActive\(\)\)"),
    (f"{APP}/platform/windows/gui/runtime/session_microphone_defaults.cpp",
     "SessionMicrophoneDefaults::{} leaves the system default microphone alone",
     r"\n(?:void|MicrophoneInputStatus) SessionMicrophoneDefaults::(\w+)\([^)]*\) \{",
     r"if \(platform::TestProfileActive\(\)\) return(?: MicrophoneInputStatus::ready)?;"),
]
# Số định nghĩa tối thiểu mỗi dòng FIRST_STATEMENT phải tìm thấy, để đổi tên hàm không làm cổng câm.
MIN_DEFINITIONS = {"path_backend.cpp": 3, "path_manager.cpp": 3, "credential_store.cpp": 6,
                   "credential_store.mm": 3, "autostart.cpp": 3, "session_microphone_defaults.cpp": 3}
PROFILE_KINDS = {"Config": "config", "Cache": "cache", "Log": "logs"}
TRIVIAL_BODY = re.compile(r"^\s*(?:if \(missing\) \*missing = (?:true|false);\s*)?return false;\s*$")


def body_after(text, start):
    """Thân hàm từ dấu { ở start-1 tới dấu } khớp với nó (đếm ngoặc, bỏ qua chuỗi và comment đơn giản)."""
    depth, index = 1, start
    while index < len(text) and depth:
        character = text[index]
        if character == "/" and text.startswith("//", index):
            index = text.find("\n", index)
            if index < 0:
                break
            continue
        if character in "\"'":
            end = index + 1
            while end < len(text) and text[end] != character:
                end += 2 if text[end] == "\\" else 1
            index = end + 1
            continue
        depth += {"{": 1, "}": -1}.get(character, 0)
        index += 1
    return text[start:index - 1]


def wiring_problems(root):
    root = Path(root)
    problems = []
    cache = {}

    def read(path):
        if path not in cache:
            file = root / path
            cache[path] = file.read_text(encoding="utf-8", errors="replace") if file.is_file() else None
            if cache[path] is None:
                problems.append(f"{path}: missing")
        return cache[path]

    for path, what, pattern in REQUIRED:
        text = read(path)
        if text is not None and not re.search(pattern, text):
            problems.append(f"{path}: {what}")
    for path, what, call, condition in EVERY_CALL:
        text = read(path)
        if text is None:
            continue
        matches = list(re.finditer(call, text))
        if not matches:
            problems.append(f"{path}: {what} (no call found)")
        for match in matches:
            before = text[:match.start()].rstrip()
            if not re.search(condition + r"$", before):
                line = text.count("\n", 0, match.start()) + 1
                problems.append(f"{path}:{line}: {what}")
    for path, what, definition, statement in FIRST_STATEMENT:
        text = read(path)
        if text is None:
            continue
        found = 0
        for match in re.finditer(definition, text):
            body = body_after(text, match.end())
            if TRIVIAL_BODY.match(body):
                continue
            found += 1
            name = match.group(1)
            expected = statement.replace("{kind}", PROFILE_KINDS.get(name, "")).replace("{name}", name)
            if not re.match(r"\s*(?://[^\n]*\n\s*)*" + expected, body):
                line = text.count("\n", 0, match.start() + 1) + 1
                problems.append(f"{path}:{line}: {what.format(name)}")
        if found < MIN_DEFINITIONS[Path(path).name]:
            problems.append(f"{path}: expected {MIN_DEFINITIONS[Path(path).name]} guarded definitions, "
                            f"found {found} ({what.format('...')})")
    return list(dict.fromkeys(problems))


@gate("test-profile-wiring", 14)
def gate_test_profile_wiring(context):
    return wiring_problems(context.root)


# Seed và ngôn ngữ cố định: cùng bản build cho cùng chuỗi thao tác, nên FAIL tái hiện được bằng tay.
GUI_SMOKE_SEEDS = (1, 2, 3)
GUI_SMOKE_LANGUAGES = "en,vi"
GUI_SMOKE_STEPS = 40
GUI_SMOKE_TIMEOUT = 1800
# Quá giờ thì fuzzer có chừng này giây để tự dừng app, helper và xoá hồ sơ trước khi bị giết cả cây.
GUI_SMOKE_STOP_GRACE = 60


class KillOnCloseJob:
    """Windows: Job Object giết mọi tiến trình trong nó khi handle job đóng lại.

    Con cháu của tiến trình đã gắn vào job tự vào cùng job (không tiến trình nào xin tách khỏi job),
    nên app ở nhóm tiến trình riêng và helper UIA vẫn bị dọn khi fuzzer đã thoát trước chúng; còn
    taskkill /T chỉ đi theo quan hệ cha con, không tới được con mồ côi của một fuzzer đã chết.
    """

    LIMIT_KILL_ON_JOB_CLOSE = 0x2000
    EXTENDED_LIMIT_INFORMATION = 9
    PROCESS_SET_QUOTA = 0x0100
    PROCESS_TERMINATE = 0x0001

    def __init__(self, pid):
        import ctypes
        from ctypes import wintypes

        class BasicLimits(ctypes.Structure):
            _fields_ = [("PerProcessUserTimeLimit", ctypes.c_int64), ("PerJobUserTimeLimit", ctypes.c_int64),
                        ("LimitFlags", wintypes.DWORD), ("MinimumWorkingSetSize", ctypes.c_size_t),
                        ("MaximumWorkingSetSize", ctypes.c_size_t), ("ActiveProcessLimit", wintypes.DWORD),
                        ("Affinity", ctypes.c_size_t), ("PriorityClass", wintypes.DWORD),
                        ("SchedulingClass", wintypes.DWORD)]

        class ExtendedLimits(ctypes.Structure):
            _fields_ = [("BasicLimitInformation", BasicLimits), ("IoInfo", ctypes.c_uint64 * 6),
                        ("ProcessMemoryLimit", ctypes.c_size_t), ("JobMemoryLimit", ctypes.c_size_t),
                        ("PeakProcessMemoryUsed", ctypes.c_size_t), ("PeakJobMemoryUsed", ctypes.c_size_t)]

        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel32.CreateJobObjectW.restype = wintypes.HANDLE
        kernel32.CreateJobObjectW.argtypes = (ctypes.c_void_p, wintypes.LPCWSTR)
        kernel32.SetInformationJobObject.argtypes = (wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD)
        kernel32.OpenProcess.restype = wintypes.HANDLE
        kernel32.OpenProcess.argtypes = (wintypes.DWORD, wintypes.BOOL, wintypes.DWORD)
        kernel32.AssignProcessToJobObject.argtypes = (wintypes.HANDLE, wintypes.HANDLE)
        kernel32.TerminateJobObject.argtypes = (wintypes.HANDLE, wintypes.UINT)
        kernel32.CloseHandle.argtypes = (wintypes.HANDLE,)
        self.kernel32 = kernel32
        self.handle = kernel32.CreateJobObjectW(None, None)
        if not self.handle:
            raise OSError(ctypes.get_last_error(), "CreateJobObjectW failed")
        try:
            limits = ExtendedLimits()
            limits.BasicLimitInformation.LimitFlags = self.LIMIT_KILL_ON_JOB_CLOSE
            if not kernel32.SetInformationJobObject(self.handle, self.EXTENDED_LIMIT_INFORMATION,
                                                    ctypes.byref(limits), ctypes.sizeof(limits)):
                raise OSError(ctypes.get_last_error(), "SetInformationJobObject failed")
            process = kernel32.OpenProcess(self.PROCESS_SET_QUOTA | self.PROCESS_TERMINATE, False, pid)
            if not process:
                raise OSError(ctypes.get_last_error(), "OpenProcess failed")
            try:
                if not kernel32.AssignProcessToJobObject(self.handle, process):
                    raise OSError(ctypes.get_last_error(), "AssignProcessToJobObject failed")
            finally:
                kernel32.CloseHandle(process)
        except BaseException:
            self.close()
            raise

    def terminate(self):
        if self.handle:
            self.kernel32.TerminateJobObject(self.handle, 1)

    def close(self):
        """Đóng job: mọi tiến trình còn trong nó bị giết."""
        if self.handle:
            self.kernel32.CloseHandle(self.handle)
            self.handle = None


def kill_tree(process, job=None):
    """Giết tiến trình và mọi tiến trình con cháu cùng cây (hay cùng job) của nó."""
    if os.name == "nt":
        if job is not None:
            job.terminate()
        # taskkill /T đi theo quan hệ cha con, nên tới được cả app (nhóm tiến trình riêng) lẫn helper UIA
        # khi fuzzer còn sống; là lớp dự phòng khi không tạo được job.
        with contextlib.suppress(OSError, subprocess.TimeoutExpired):
            subprocess.run(["taskkill", "/T", "/F", "/PID", str(process.pid)], capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=60)
    else:
        with contextlib.suppress(ProcessLookupError, PermissionError):
            os.killpg(process.pid, signal.SIGKILL)
    with contextlib.suppress(OSError):
        process.kill()


def kill_launched_from(root):
    """POSIX: giết mọi tiến trình chạy một binary nằm dưới root.

    App macOS chạy ở session riêng nên killpg không tới; nó chạy từ bản sao binary trong thư mục
    làm việc của fuzzer, nên đường dẫn đó chỉ ra đúng app của lượt này, không đụng app đã cài.
    """
    if os.name == "nt":
        return
    try:
        listing = subprocess.run(["ps", "-axo", "pid=,args="], capture_output=True, text=True, errors="replace",
                                 stdin=subprocess.DEVNULL, timeout=30).stdout
    except (OSError, subprocess.TimeoutExpired):
        return
    prefix = str(root) + os.sep
    for line in listing.splitlines():
        pid, _, args = line.strip().partition(" ")
        if pid.isdigit() and args.lstrip().startswith(prefix):
            with contextlib.suppress(ProcessLookupError, PermissionError):
                os.kill(int(pid), signal.SIGKILL)


def run_reaped(command, cwd, timeout, grace, work_root):
    """Chạy fuzzer có hạn giờ; quá hạn thì không để lại app, helper hay hồ sơ tạm nào.

    Trả về (mã thoát, stdout, stderr, có quá giờ không). Quá giờ thì trước hết xin fuzzer dừng
    (SIGTERM, trên Windows là CTRL_BREAK) để nó tự dừng app và helper như cuối một lượt thường;
    hết grace mà chưa xong thì giết cả cây, rồi mọi tiến trình còn chạy từ work_root. Dù fuzzer thoát
    thế nào, con cháu nó để lại đều bị dọn khi cổng trả về: POSIX qua killpg và quét work_root, Windows
    qua Job Object kill-on-close.
    """
    if os.name == "nt":
        group = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
    else:
        group = {"start_new_session": True}
    process = subprocess.Popen(command, cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, text=True, errors="replace", **group)
    job = None
    if os.name == "nt":
        # Gắn ngay sau khi tạo: fuzzer chỉ khởi động app và helper sau khi đã nạp backend và kiểm tham số.
        try:
            job = KillOnCloseJob(process.pid)
        except OSError as error:
            print(f"gui-smoke-fuzz: no kill-on-close job ({error}); a timeout falls back to taskkill /T",
                  file=sys.stderr, flush=True)
    timed_out = False
    try:
        try:
            stdout, stderr = process.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            timed_out = True
            with contextlib.suppress(OSError):
                if os.name == "nt":
                    process.send_signal(signal.CTRL_BREAK_EVENT)
                else:
                    os.killpg(process.pid, signal.SIGTERM)
            try:
                stdout, stderr = process.communicate(timeout=grace)
            except subprocess.TimeoutExpired:
                kill_tree(process, job)
                kill_launched_from(work_root)
                try:
                    stdout, stderr = process.communicate(timeout=30)
                except subprocess.TimeoutExpired:
                    stdout, stderr = "", "output lost: a process kept the fuzzer's pipes open after the kill"
    finally:
        if job is not None:
            # Fuzzer đã thoát thì job không còn ai cần chờ: app hay helper nó để lại bị giết khi job đóng.
            job.close()
        if os.name != "nt":
            # Fuzzer đã thoát thì nhóm của nó không còn ai cần chờ; tiến trình sót lại (screencapture...) đi theo.
            with contextlib.suppress(ProcessLookupError, PermissionError):
                os.killpg(process.pid, signal.SIGKILL)
        kill_launched_from(work_root)
        shutil.rmtree(work_root, ignore_errors=True)
    return process.returncode, stdout, stderr, timed_out


@gate("gui-smoke-fuzz", 14)
def gate_gui_smoke_fuzz(context):
    binary = context.gui_binary
    if binary is None:
        return ["needs --gui-binary (verify_local.sh mac --gui <binary>)"]
    if sys.platform not in ("darwin", "win32"):
        return [f"the GUI fuzzer drives macOS and Windows accessibility only, not {sys.platform}"]
    script = context.root / "scripts" / "verify" / "gui_smoke_fuzz.py"
    out = Path(tempfile.mkdtemp(prefix="crossdesk-gui-smoke-gate-"))
    # Hồ sơ và bản sao binary của mọi lượt nằm dưới work_root, để quá giờ thì dọn được hết.
    work_root = Path(tempfile.mkdtemp(prefix="crossdesk-gui-smoke-work-")).resolve()
    command = [sys.executable, "-B", str(script), "--binary", str(binary), "--steps", str(GUI_SMOKE_STEPS),
               "--languages", GUI_SMOKE_LANGUAGES, "--out", str(out), "--work-root", str(work_root)]
    for seed in GUI_SMOKE_SEEDS:
        command += ["--seed", str(seed)]
    returncode, stdout, stderr, timed_out = run_reaped(command, context.root, GUI_SMOKE_TIMEOUT,
                                                       GUI_SMOKE_STOP_GRACE, work_root)
    if timed_out:
        return [f"timed out after {GUI_SMOKE_TIMEOUT}s; the app and its helpers were stopped; traces in {out}"]
    lines = stdout.splitlines()
    problems = [line.removeprefix("GUI-SMOKE FAIL ") for line in lines if line.startswith("GUI-SMOKE FAIL ")]
    passed = [line for line in lines if line.startswith("GUI-SMOKE PASS ")]
    expected = len(GUI_SMOKE_SEEDS) * len(GUI_SMOKE_LANGUAGES.split(","))
    if returncode != 0 or "GUI-SMOKE OK" not in lines or len(passed) != expected:
        if not problems:
            tail = (stdout + stderr).strip().splitlines()[-5:]
            problems.append(f"exit {returncode}, {len(passed)}/{expected} runs passed: " + " | ".join(tail))
        problems.append(f"screenshots, traces and logs kept in {out}")
        return problems
    for line in passed:
        context.note(line.removeprefix("GUI-SMOKE PASS "))
    shutil.rmtree(out, ignore_errors=True)
    return []


WINDOW_CAPTURE_SKIP = ("SKIPPED, not a pass: real window capture on Windows needs a signed-in desktop "
                       "session and this run has none (session 0 over ssh); run gui_smoke_fuzz.py "
                       "--real-window-capture --binary <crossdesk.exe> there by hand (docs/VERIFY.md, Chưa phủ)")


@gate("gui-window-capture", 14)
def gate_gui_window_capture(context):
    from regression_gates import Skip
    raise Skip(WINDOW_CAPTURE_SKIP)


@gate("win-activation-guard", 14)
def gate_win_activation_guard(context):
    from regression_gates import Skip, compile_cxx, find_cxx
    if sys.platform != "win32":
        raise Skip("Windows only: the activation guard is a Win32 CBT hook (macOS: test-profile-wiring)")
    compiler = find_cxx()
    if not compiler:
        return ["needs a C++ compiler (set CXX)"]
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-activation-") as directory:
        binary = Path(directory) / "win_test_activation_guard_test.exe"
        error = compile_cxx(compiler, [context.root / ACTIVATION_GUARD_TEST], binary,
                            [context.root / APP], libraries=["-luser32"])
        if error:
            return [f"cannot build {ACTIVATION_GUARD_TEST}: {error}"]
        try:
            result = subprocess.run([str(binary)], capture_output=True, text=True, errors="replace",
                                    timeout=120, stdin=subprocess.DEVNULL)
        except subprocess.TimeoutExpired:
            return ["win_test_activation_guard_test timed out after 120s"]
    if result.returncode != 0 or "win_test_activation_guard_test passed" not in result.stdout.splitlines():
        lines = (result.stdout + result.stderr).strip().splitlines()
        return [f"win_test_activation_guard_test exited {result.returncode}"] + lines[-20:]
    return []


SLINT_ROOT = f"{APP}/gui/ui"
EXPANDABLE = re.compile(r"\baccessible-expandable\s*:\s*(?!false\s*;)")
EXPAND_ACTION = re.compile(r"\baccessible-action-expand\s*=>")


def enclosing_block(text, position):
    """Vị trí ngay sau dấu { mở phần tử chứa position (đếm ngoặc ngược, đủ cho mã Slint của repo)."""
    depth = 0
    for index in range(position - 1, -1, -1):
        character = text[index]
        if character == "}":
            depth += 1
        elif character == "{":
            if depth == 0:
                return index + 1
            depth -= 1
    return 0


def top_level(body):
    """Thân phần tử với nội dung các khối con đã bỏ, để chỉ xét thuộc tính của chính phần tử đó."""
    kept, depth = [], 0
    for character in body:
        if character == "}":
            depth -= 1
        if depth == 0:
            kept.append(character)
        if character == "{":
            depth += 1
    return "".join(kept)


def expand_action_problems(root):
    root = Path(root)
    problems = []
    for file in sorted((root / SLINT_ROOT).rglob("*.slint")):
        text = file.read_text(encoding="utf-8", errors="replace")
        for match in EXPANDABLE.finditer(text):
            start = enclosing_block(text, match.start())
            if not EXPAND_ACTION.search(top_level(body_after(text, start))):
                line = text.count("\n", 0, match.start()) + 1
                problems.append(f"{file.relative_to(root).as_posix()}:{line}: accessible-expandable without "
                                "accessible-action-expand (UI Automation Expand would do nothing)")
    return problems


@gate("slint-expand-action", 14)
def gate_slint_expand_action(context):
    return expand_action_problems(context.root)
