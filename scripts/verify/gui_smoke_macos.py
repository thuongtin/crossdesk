"""Backend macOS của gui_smoke_fuzz.py: khởi động binary, đọc và bấm UI qua Accessibility, chụp cửa sổ.

Chỉ dùng thư viện chuẩn: ctypes gọi CoreFoundation, ApplicationServices (AXUIElement) và
CoreGraphics (danh sách cửa sổ); ảnh chụp bằng screencapture -l <id cửa sổ>, nên chỉ cửa sổ của bản
kiểm thử lọt vào ảnh. Mọi thao tác là lời gọi accessibility ngữ nghĩa (AXPress, đặt AXValue, đặt
AXSize): không di chuột, không gửi phím, không kích hoạt app. Tiến trình chạy fuzzer cần quyền
Accessibility và Screen Recording; thiếu quyền thì preflight() báo lỗi chứ không tự mở hộp thoại xin quyền.
"""

from __future__ import annotations

import ctypes
import ctypes.util
import os
import re
import shutil
import signal
import stat
import subprocess
import tempfile
import time
from pathlib import Path

from gui_smoke_types import (MIN_WINDOW_POINTS, Capture, Element, FuzzFailure, Window, read_bmp)

_void = ctypes.c_void_p
UTF8 = 0x08000100
CF_NUMBER_DOUBLE = 13
CF_NUMBER_INT = 9
AX_VALUE_CGSIZE = 2
AX_MESSAGING_TIMEOUT = 3.0
WINDOW_LIST_ON_SCREEN_ONLY = 1
WINDOW_LIST_EXCLUDE_DESKTOP = 16
# Tên tiến trình riêng: báo cáo crash mang tên này nên không lẫn với CrossDesk đã cài.
PROCESS_NAME = "CrossDeskSmoke"
CRASH_DIRECTORY = Path.home() / "Library" / "Logs" / "DiagnosticReports"
MAX_ELEMENTS = 4000
# Từ ba lệnh screencapture cùng chạy trở lên, macOS trả "could not create image from window" cho một phần trong số
# đó. Nhiều lượt verify trên một máy vì vậy làm hỏng ảnh của nhau: mỗi lúc chỉ một lệnh được chụp (khoá chung của
# user), và lệnh chụp của chương trình khác chen vào thì thử lại.
CAPTURE_LOCK = Path(tempfile.gettempdir()) / "crossdesk-screencapture.lock"
CAPTURE_ATTEMPTS = 5
CAPTURE_RETRY_SECONDS = 0.5


def open_capture_lock(path):
    """Mở tệp khoá mà không đụng tới nội dung của nó. Tên tệp đoán được và có thể nằm trong /tmp dùng chung (khi TMPDIR
    trỏ tới đó), nên user khác có thể đặt sẵn ở đó một liên kết tới tệp của user này: không đi theo liên kết, không
    cắt ngắn, và chỉ nhận tệp thường của chính user này."""
    try:
        lock = os.open(path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_CLOEXEC, 0o600)
    except OSError as error:
        raise FuzzFailure(f"cannot open the capture lock {path}: {error.strerror}") from error
    info = os.fstat(lock)
    if not stat.S_ISREG(info.st_mode) or info.st_uid != os.geteuid() or info.st_nlink != 1:
        os.close(lock)
        raise FuzzFailure(f"the capture lock {path} is not a plain file of this user")
    return lock


# Vai trò AX thô -> vai trò trừu tượng của bảng màn hình; vai trò khác bị bỏ qua.
ROLES = {
    "AXButton": "button",
    "AXCheckBox": "switch",
    "AXRadioButton": "tab",
    "AXTextField": "field",
    "AXStaticText": "text",
    "AXPopUpButton": "popup",
    "AXComboBox": "popup",
}


class CGSize(ctypes.Structure):
    _fields_ = [("width", ctypes.c_double), ("height", ctypes.c_double)]


def _bind(library, name, restype, argtypes):
    function = getattr(library, name)
    function.restype = restype
    function.argtypes = argtypes
    return function


class _Owned:
    """Một tham chiếu CF mà fuzzer giữ (+1); đối tượng Python bị thu hồi thì CFRelease theo.

    Truyền thẳng vào hàm ctypes được nhờ _as_parameter_. Phần tử của một ảnh chụp cây AX sống
    đúng bằng thời gian ảnh chụp đó còn được dùng, nên bộ nhớ native không tăng theo số bước.
    """

    __slots__ = ("_as_parameter_",)

    def __init__(self, ref):
        self._as_parameter_ = ref

    def __del__(self):
        if self._as_parameter_ and _API is not None:
            _API.CFRelease(self._as_parameter_)
            self._as_parameter_ = None


class _Api:
    """Các hàm C cần dùng, nạp một lần."""

    def __init__(self):
        cf = ctypes.CDLL(ctypes.util.find_library("CoreFoundation"))
        ax = ctypes.CDLL(ctypes.util.find_library("ApplicationServices"))
        cg = ctypes.CDLL(ctypes.util.find_library("CoreGraphics"))
        self.CFStringCreateWithCString = _bind(cf, "CFStringCreateWithCString", _void,
                                               [_void, ctypes.c_char_p, ctypes.c_uint32])
        self.CFStringGetCString = _bind(cf, "CFStringGetCString", ctypes.c_bool,
                                        [_void, ctypes.c_char_p, ctypes.c_long, ctypes.c_uint32])
        self.CFStringGetLength = _bind(cf, "CFStringGetLength", ctypes.c_long, [_void])
        self.CFArrayGetCount = _bind(cf, "CFArrayGetCount", ctypes.c_long, [_void])
        self.CFArrayGetValueAtIndex = _bind(cf, "CFArrayGetValueAtIndex", _void, [_void, ctypes.c_long])
        self.CFDictionaryGetValue = _bind(cf, "CFDictionaryGetValue", _void, [_void, _void])
        self.CFGetTypeID = _bind(cf, "CFGetTypeID", ctypes.c_ulong, [_void])
        self.CFBooleanGetValue = _bind(cf, "CFBooleanGetValue", ctypes.c_bool, [_void])
        self.CFNumberGetValue = _bind(cf, "CFNumberGetValue", ctypes.c_bool, [_void, ctypes.c_int, _void])
        self.CFRelease = _bind(cf, "CFRelease", None, [_void])
        self.CFRetain = _bind(cf, "CFRetain", _void, [_void])
        self.string_type = _bind(cf, "CFStringGetTypeID", ctypes.c_ulong, [])()
        self.array_type = _bind(cf, "CFArrayGetTypeID", ctypes.c_ulong, [])()
        self.boolean_type = _bind(cf, "CFBooleanGetTypeID", ctypes.c_ulong, [])()
        self.number_type = _bind(cf, "CFNumberGetTypeID", ctypes.c_ulong, [])()
        self.AXIsProcessTrusted = _bind(ax, "AXIsProcessTrusted", ctypes.c_bool, [])
        self.AXUIElementCreateApplication = _bind(ax, "AXUIElementCreateApplication", _void, [ctypes.c_int])
        self.AXUIElementCreateSystemWide = _bind(ax, "AXUIElementCreateSystemWide", _void, [])
        self.AXUIElementCopyAttributeValue = _bind(ax, "AXUIElementCopyAttributeValue", ctypes.c_int,
                                                   [_void, _void, ctypes.POINTER(_void)])
        self.AXUIElementSetAttributeValue = _bind(ax, "AXUIElementSetAttributeValue", ctypes.c_int,
                                                  [_void, _void, _void])
        self.AXUIElementPerformAction = _bind(ax, "AXUIElementPerformAction", ctypes.c_int, [_void, _void])
        self.AXUIElementSetMessagingTimeout = _bind(ax, "AXUIElementSetMessagingTimeout", ctypes.c_int,
                                                    [_void, ctypes.c_float])
        self.AXUIElementGetPid = _bind(ax, "AXUIElementGetPid", ctypes.c_int, [_void, ctypes.POINTER(ctypes.c_int)])
        self.AXValueCreate = _bind(ax, "AXValueCreate", _void, [ctypes.c_int, _void])
        self.AXValueGetValue = _bind(ax, "AXValueGetValue", ctypes.c_bool, [_void, ctypes.c_int, _void])
        self.CGWindowListCopyWindowInfo = _bind(cg, "CGWindowListCopyWindowInfo", _void,
                                                [ctypes.c_uint32, ctypes.c_uint32])
        self.CGPreflightScreenCaptureAccess = _bind(cg, "CGPreflightScreenCaptureAccess", ctypes.c_bool, [])
        self.keys = {}

    def key(self, text):
        # Chuỗi khoá sống suốt tiến trình, nên tạo một lần rồi dùng lại.
        if text not in self.keys:
            self.keys[text] = self.CFStringCreateWithCString(None, text.encode(), UTF8)
        return self.keys[text]

    def to_python(self, ref):
        """Đọc một giá trị CF mượn (quy tắc Get): không đổi quyền sở hữu, mảng ra con trỏ mượn."""
        if not ref:
            return None
        kind = self.CFGetTypeID(ref)
        if kind == self.string_type:
            size = self.CFStringGetLength(ref) * 4 + 1
            buffer = ctypes.create_string_buffer(size)
            return buffer.value.decode() if self.CFStringGetCString(ref, buffer, size, UTF8) else ""
        if kind == self.boolean_type:
            return bool(self.CFBooleanGetValue(ref))
        if kind == self.number_type:
            value = ctypes.c_double()
            self.CFNumberGetValue(ref, CF_NUMBER_DOUBLE, ctypes.byref(value))
            return value.value
        if kind == self.array_type:
            return [self.CFArrayGetValueAtIndex(ref, index) for index in range(self.CFArrayGetCount(ref))]
        return ref

    def take(self, ref):
        """Nhận một giá trị CF đã sở hữu (+1, từ hàm Copy hay Create) và không để rò nó.

        Chuỗi, số, bool thành giá trị Python rồi CFRelease ngay. Mảng được CFRelease sau khi
        CFRetain từng phần tử vào _Owned; tham chiếu loại khác (AXUIElement) thành _Owned.
        """
        if not ref:
            return None
        kind = self.CFGetTypeID(ref)
        if kind == self.array_type:
            items = [_Owned(self.CFRetain(self.CFArrayGetValueAtIndex(ref, index)))
                     for index in range(self.CFArrayGetCount(ref))]
            self.CFRelease(ref)
            return items
        if kind in (self.string_type, self.boolean_type, self.number_type):
            value = self.to_python(ref)
            self.CFRelease(ref)
            return value
        return _Owned(ref)

    def attribute(self, element, name):
        """(mã lỗi AX, giá trị Python); giá trị None khi lỗi. Giá trị copy ra không bị rò."""
        out = _void()
        error = self.AXUIElementCopyAttributeValue(element, self.key(name), ctypes.byref(out))
        value = self.take(out.value)
        return error, (value if error == 0 else None)

    def dictionary_value(self, dictionary, name):
        return self.to_python(self.CFDictionaryGetValue(dictionary, self.key(name)))


_API = None


def api():
    global _API
    if _API is None:
        _API = _Api()
    return _API


def preflight():
    if not api().AXIsProcessTrusted():
        raise FuzzFailure("this process is not trusted for Accessibility; allow the terminal app in "
                          "System Settings > Privacy & Security > Accessibility")
    if not api().CGPreflightScreenCaptureAccess():
        raise FuzzFailure("this process may not capture windows; allow the terminal app in "
                          "System Settings > Privacy & Security > Screen Recording")
    if not shutil.which("screencapture"):
        raise FuzzFailure("screencapture is missing")


def _signal_name(code):
    try:
        return signal.Signals(-code).name
    except ValueError:
        return f"signal {-code}"


class Backend:
    """Một tiến trình CrossDesk kiểm thử, khởi động từ bản sao binary mang tên PROCESS_NAME."""

    def __init__(self, binary, profile, work, out):
        self.out = Path(out)
        self.out.mkdir(parents=True, exist_ok=True)
        self.stdout_path = self.out / "stdout.txt"
        self.stderr_path = self.out / "stderr.txt"
        self.work = Path(work)
        copy = self.work / PROCESS_NAME
        shutil.copy2(binary, copy)
        env = dict(os.environ)
        # Binary dev nạp dylib của MiniRTC và Slint từ thư mục build; bản đóng gói có chữ ký bỏ qua biến này.
        env["DYLD_LIBRARY_PATH"] = str(Path(binary).parent)
        env["CROSSDESK_TEST_PROFILE"] = str(profile)
        self.started = time.time()
        with open(self.stdout_path, "wb") as stdout, open(self.stderr_path, "wb") as stderr:
            self.process = subprocess.Popen([str(copy)], cwd=str(self.work), env=env, stdin=subprocess.DEVNULL,
                                            stdout=stdout, stderr=stderr, start_new_session=True)
        self.pid = self.process.pid
        try:
            self.app = _Owned(api().AXUIElementCreateApplication(self.pid))
            api().AXUIElementSetMessagingTimeout(self.app, AX_MESSAGING_TIMEOUT)
        except BaseException:
            # Lượt bị dừng ngay sau khi app lên: run_language chưa có backend để stop(), nên tự dừng app.
            self.process.kill()
            self.process.wait(timeout=10)
            raise
        self.capture_path = self.work / "capture.bmp"

    def exit_status(self):
        code = self.process.poll()
        if code is None:
            return None
        return f"killed by {_signal_name(code)}" if code < 0 else f"exit code {code}"

    def stop(self):
        """Dừng app; trả về lỗi khi app đã tự thoát trước khi được dừng."""
        status = self.exit_status()
        if status is None:
            # SIGTERM không làm app thoát (nó chỉ ẩn xuống khay), nên chờ ngắn rồi SIGKILL.
            self.process.terminate()
            try:
                self.process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait(timeout=10)
            return None
        return f"the app exited before the run ended ({status})"

    def keep_logs(self, logs):
        if Path(logs).is_dir():
            shutil.copytree(logs, self.out / "app-logs", dirs_exist_ok=True)

    def windows(self):
        error, windows = api().attribute(self.app, "AXWindows")
        if error != 0:
            # -25204: app không trả lời trong AX_MESSAGING_TIMEOUT; lúc khởi động thì chưa có cửa sổ.
            if error == -25204 and time.time() - self.started > 15:
                raise FuzzFailure("the app stopped answering accessibility requests (hung main thread?)")
            return []
        result = []
        for handle in windows or []:
            _, title = api().attribute(handle, "AXTitle")
            elements = []
            self._walk(handle, elements, 0)
            result.append(Window(title or "", elements, handle))
        return result

    def _walk(self, handle, elements, depth):
        if depth > 60 or len(elements) >= MAX_ELEMENTS:
            return
        _, role = api().attribute(handle, "AXRole")
        abstract = ROLES.get(role)
        if abstract:
            _, subrole = api().attribute(handle, "AXSubrole")
            if role == "AXButton" and subrole == "AXCloseButton":
                abstract = "close"
            elif role == "AXButton" and subrole in ("AXMinimizeButton", "AXZoomButton", "AXFullScreenButton"):
                abstract = None
        if abstract:
            if abstract == "text":
                _, name = api().attribute(handle, "AXValue")
            else:
                _, name = api().attribute(handle, "AXTitle")
                if not name:
                    _, name = api().attribute(handle, "AXDescription")
            _, enabled = api().attribute(handle, "AXEnabled")
            elements.append(Element(abstract, name if isinstance(name, str) else "", enabled is not False, handle))
        _, children = api().attribute(handle, "AXChildren")
        for child in children or []:
            self._walk(child, elements, depth + 1)

    def press(self, element):
        error = api().AXUIElementPerformAction(element.handle, api().key("AXPress"))
        if error != 0:
            raise FuzzFailure(f"AXPress on {element.role} '{element.name}' failed with AX error {error}")

    def set_text(self, element, text):
        value = api().CFStringCreateWithCString(None, text.encode(), UTF8)
        try:
            error = api().AXUIElementSetAttributeValue(element.handle, api().key("AXValue"), value)
        finally:
            api().CFRelease(value)
        if error != 0:
            raise FuzzFailure(f"setting the text of {element.role} '{element.name}' failed with AX error {error}")

    def resize(self, window, width, height):
        size = CGSize(width, height)
        value = api().AXValueCreate(AX_VALUE_CGSIZE, ctypes.byref(size))
        try:
            error = api().AXUIElementSetAttributeValue(window.handle, api().key("AXSize"), value)
        finally:
            api().CFRelease(value)
        if error != 0:
            raise FuzzFailure(f"resizing {window.title!r} failed with AX error {error}")
        out = _void()
        if api().AXUIElementCopyAttributeValue(window.handle, api().key("AXSize"), ctypes.byref(out)) != 0:
            raise FuzzFailure(f"cannot read the size of {window.title!r} after resizing")
        actual = CGSize()
        api().AXValueGetValue(out.value, AX_VALUE_CGSIZE, ctypes.byref(actual))
        api().CFRelease(out.value)
        return int(actual.width), int(actual.height)

    def app_is_frontmost(self):
        _, frontmost = api().attribute(self.app, "AXFrontmost")
        if frontmost:
            return True
        error, focused = api().attribute(_Owned(api().AXUIElementCreateSystemWide()), "AXFocusedApplication")
        if error != 0 or not focused:
            return False
        pid = ctypes.c_int()
        return api().AXUIElementGetPid(focused, ctypes.byref(pid)) == 0 and pid.value == self.pid

    def _window_records(self):
        options = WINDOW_LIST_ON_SCREEN_ONLY | WINDOW_LIST_EXCLUDE_DESKTOP
        listing = api().CGWindowListCopyWindowInfo(options, 0)
        if not listing:
            raise FuzzFailure("CGWindowListCopyWindowInfo returned nothing")
        records = []
        try:
            for entry in api().to_python(listing):
                if int(api().dictionary_value(entry, "kCGWindowOwnerPID") or -1) != self.pid:
                    continue
                if int(api().dictionary_value(entry, "kCGWindowLayer") or 0) != 0:
                    continue
                bounds = api().CFDictionaryGetValue(entry, api().key("kCGWindowBounds"))
                width = api().dictionary_value(bounds, "Width") or 0
                height = api().dictionary_value(bounds, "Height") or 0
                if width < MIN_WINDOW_POINTS[0] or height < MIN_WINDOW_POINTS[1]:
                    continue
                number = int(api().dictionary_value(entry, "kCGWindowNumber"))
                name = api().dictionary_value(entry, "kCGWindowName") or f"window {number}"
                alpha = api().dictionary_value(entry, "kCGWindowAlpha")
                records.append((number, name, width, 1.0 if alpha is None else alpha))
        finally:
            api().CFRelease(listing)
        return records

    def _capture(self, number, name):
        import fcntl  # module này cũng được nạp trên Windows, nơi không có fcntl

        command = ["screencapture", "-x", "-o", "-t", "bmp", f"-l{number}", str(self.capture_path)]
        for attempt in range(CAPTURE_ATTEMPTS):
            if attempt:
                time.sleep(CAPTURE_RETRY_SECONDS)
            self.capture_path.unlink(missing_ok=True)
            lock = open_capture_lock(CAPTURE_LOCK)
            try:
                fcntl.flock(lock, fcntl.LOCK_EX)
                done = subprocess.run(command, capture_output=True, text=True, timeout=30)
            finally:
                os.close(lock)
            if done.returncode == 0 and self.capture_path.is_file():
                return
        raise FuzzFailure(f"screencapture of {name!r} failed {CAPTURE_ATTEMPTS} times (exit {done.returncode}): "
                          f"{(done.stderr or done.stdout).strip()[:200]}")

    def captures(self):
        result = []
        for number, name, width, alpha in self._window_records():
            self._capture(number, name)
            try:
                image_width, image_height, pixels = read_bmp(self.capture_path.read_bytes())
            except ValueError as error:
                raise FuzzFailure(f"cannot read the capture of {name!r}: {error}") from error
            finally:
                self.capture_path.unlink(missing_ok=True)
            result.append(Capture(name, image_width, image_height, pixels, image_width / width, alpha))
        return result

    def crash_reports(self):
        """Báo cáo crash mới của chính tiến trình này (khớp tên và pid) từ lúc khởi động."""
        found = []
        try:
            entries = list(CRASH_DIRECTORY.glob(f"{PROCESS_NAME}*"))
        except OSError:
            return found
        pid_pattern = re.compile(rf'"pid"\s*:\s*{self.pid}\b')
        for entry in entries:
            try:
                if entry.stat().st_mtime < self.started - 1:
                    continue
                text = entry.read_text(errors="replace")
            except OSError:
                continue
            if pid_pattern.search(text) or '"pid"' not in text:
                found.append(entry.name)
        return found
