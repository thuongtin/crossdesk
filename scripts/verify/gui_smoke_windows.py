"""Backend Windows của gui_smoke_fuzz.py: khởi động bản build, đọc và bấm UI qua UI Automation.

Chạy được trong session 0 (ssh), nơi cửa sổ có thật và UI Automation trả lời đủ, nhưng không có
màn hình nên chụp cửa sổ chỉ ra một màu. Vì vậy ảnh để kiểm cửa sổ trống là ảnh dựng do chính app
xuất ra trong hồ sơ kiểm thử (apps/desktop/src/gui/runtime/test_frame_export.h): nó bắt cảnh trống
hay layout hỏng, không bắt lỗi GPU hay present. Cờ --real-window-capture (bật tay, mặc định tắt)
chụp thêm cửa sổ thật bằng PrintWindow; cờ này từ chối chạy trong session 0.

Trong session 0, Windows không gửi WM_PAINT (desktop không hiển thị) nên Slint không tự dựng lại:
popup hay hộp thoại vừa mở chưa được dựng thì cũng chưa có trong cây UIA. Vì vậy trước mỗi lần đọc
UI, backend yêu cầu một ảnh dựng; việc dựng ảnh đó đưa cảnh hiện tại vào cây accessibility.

Mọi thao tác là lời gọi ngữ nghĩa (Invoke, Toggle, SetValue qua trợ lý gui_smoke_windows_uia.ps1;
SetWindowPos với SWP_NOACTIVATE; WM_CLOSE): không di chuột, không gửi phím, không kích hoạt cửa sổ.
Module import được trên mọi hệ điều hành để test chạy trên Mac; chỉ lời gọi Win32 cần Windows.
"""

from __future__ import annotations

import base64
import ctypes
import json
import os
import queue
import shutil
import subprocess
import threading
import time
from pathlib import Path

from gui_smoke_types import (MIN_WINDOW_POINTS, POLL_SECONDS, Capture, Element, FuzzFailure, Window, read_bmp)

HELPER = Path(__file__).with_name("gui_smoke_windows_uia.ps1")
# Trợ lý biên dịch C# lúc khởi động (vài giây); sau đó mỗi lệnh UIA chỉ vài chục ms.
HELPER_START_TIMEOUT = 60.0
HELPER_TIMEOUT = 15.0
FRAME_TIMEOUT = 5.0
MAIN_TITLE = "CrossDesk"

# Công tắc của Slint (Incoming, View only, các ô trong Settings) hiện trong UIA là Button chỉ có
# Invoke, không có Toggle, nên thao tác "switch" của bảng màn hình nhận cả nút cùng tên.
ROLE_ALIASES = {"switch": ("button",)}

# Kiểu điều khiển UIA -> vai trò trừu tượng của bảng màn hình; kiểu khác bị bỏ qua.
ROLES = {
    "Button": "button",
    "CheckBox": "switch",
    "TabItem": "tab",
    "RadioButton": "tab",
    "Edit": "field",
    "Text": "text",
    "ComboBox": "popup",
}

WS_VISIBLE = 0x10000000
GWL_STYLE = -16
WM_CLOSE = 0x0010
SWP_NOMOVE = 0x0002
SWP_NOZORDER = 0x0004
SWP_NOACTIVATE = 0x0010
SWP_NOOWNERZORDER = 0x0200
STARTF_USESHOWWINDOW = 0x0001
SW_SHOWNOACTIVATE = 4
CREATE_NEW_PROCESS_GROUP = 0x00000200
LSFW_LOCK, LSFW_UNLOCK = 1, 2
PW_RENDERFULLCONTENT = 2
DIB_RGB_COLORS = 0


def abstract_role(control_type, patterns):
    """Vai trò trừu tượng của một phần tử UIA; nút có Toggle là công tắc như AXCheckBox trên Mac."""
    role = ROLES.get(control_type)
    if role == "button" and "Toggle" in patterns.split(","):
        return "switch"
    return role


def elements_from_reply(hwnd, reply):
    """Danh sách Element từ câu trả lời của lệnh uia; bỏ phần tử ẩn (offscreen) và kiểu không dùng."""
    result = []
    for item in reply.get("elements", []):
        role = abstract_role(item.get("type", ""), item.get("patterns", ""))
        if role is None or item.get("offscreen"):
            continue
        handle = ("uia", f"{hwnd} {item['id']}")
        result.append(Element(role, item.get("name") or "", bool(item.get("enabled", True)), handle))
    return result


def exit_label(code):
    """Mã thoát Windows dạng dễ đọc; mã từ 0xC0000000 trở lên là exception (crash)."""
    code &= 0xFFFFFFFF
    if code >= 0xC0000000:
        return f"exception 0x{code:08X}"
    return f"exit code {code}"


def frame_titles(titles):
    """Ánh xạ tên ảnh dựng ("main", "hub") sang tiêu đề cửa sổ đang hiện, để fuzzer ghép đúng ảnh."""
    others = [title for title in titles if title != MAIN_TITLE]
    return {"main": MAIN_TITLE, "hub": others[0] if len(others) == 1 else "CrossDesk hub"}


def report_matches(report_text, binary):
    """Report.wer của WER thuộc bản build này khi AppPath trỏ đúng tệp binary (không phân biệt hoa thường)."""
    wanted = str(binary).replace("/", "\\").lower()
    for line in report_text.splitlines():
        key, _, value = line.partition("=")
        if key.strip() == "AppPath" and value.strip().replace("/", "\\").lower() == wanted:
            return True
    return False


def crash_directories():
    roots = [os.environ.get("ProgramData"), os.environ.get("LOCALAPPDATA")]
    result = []
    for root in filter(None, roots):
        for leaf in ("ReportArchive", "ReportQueue"):
            result.append(Path(root) / "Microsoft" / "Windows" / "WER" / leaf)
    return result


class _Win32:
    """Hàm Win32 cần dùng, nạp lười để import module trên Mac không lỗi."""

    def __init__(self):
        from ctypes import wintypes
        self.wintypes = wintypes
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
        self.EnumProc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        self.EnumWindows = self._bind(user32.EnumWindows, wintypes.BOOL, [self.EnumProc, wintypes.LPARAM])
        self.GetWindowThreadProcessId = self._bind(user32.GetWindowThreadProcessId, wintypes.DWORD,
                                                   [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)])
        self.GetWindowLongW = self._bind(user32.GetWindowLongW, ctypes.c_long, [wintypes.HWND, ctypes.c_int])
        self.GetWindowTextW = self._bind(user32.GetWindowTextW, ctypes.c_int,
                                         [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int])
        self.GetWindowRect = self._bind(user32.GetWindowRect, wintypes.BOOL,
                                        [wintypes.HWND, ctypes.POINTER(wintypes.RECT)])
        self.GetForegroundWindow = self._bind(user32.GetForegroundWindow, wintypes.HWND, [])
        self.PostMessageW = self._bind(user32.PostMessageW, wintypes.BOOL,
                                       [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM])
        self.SetWindowPos = self._bind(user32.SetWindowPos, wintypes.BOOL,
                                       [wintypes.HWND, wintypes.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                                        ctypes.c_int, wintypes.UINT])
        self.LockSetForegroundWindow = self._bind(user32.LockSetForegroundWindow, wintypes.BOOL, [wintypes.UINT])
        self.PrintWindow = self._bind(user32.PrintWindow, wintypes.BOOL, [wintypes.HWND, wintypes.HDC, wintypes.UINT])
        self.GetDC = self._bind(user32.GetDC, wintypes.HDC, [wintypes.HWND])
        self.ReleaseDC = self._bind(user32.ReleaseDC, ctypes.c_int, [wintypes.HWND, wintypes.HDC])
        self.CreateCompatibleDC = self._bind(gdi32.CreateCompatibleDC, wintypes.HDC, [wintypes.HDC])
        self.CreateDIBSection = self._bind(gdi32.CreateDIBSection, wintypes.HBITMAP,
                                           [wintypes.HDC, ctypes.c_void_p, wintypes.UINT,
                                            ctypes.POINTER(ctypes.c_void_p), wintypes.HANDLE, wintypes.DWORD])
        self.SelectObject = self._bind(gdi32.SelectObject, wintypes.HGDIOBJ, [wintypes.HDC, wintypes.HGDIOBJ])
        self.DeleteObject = self._bind(gdi32.DeleteObject, wintypes.BOOL, [wintypes.HGDIOBJ])
        self.DeleteDC = self._bind(gdi32.DeleteDC, wintypes.BOOL, [wintypes.HDC])
        self.ProcessIdToSessionId = self._bind(kernel32.ProcessIdToSessionId, wintypes.BOOL,
                                               [wintypes.DWORD, ctypes.POINTER(wintypes.DWORD)])

    @staticmethod
    def _bind(function, restype, argtypes):
        function.restype = restype
        function.argtypes = argtypes
        return function

    def session_id(self):
        session = self.wintypes.DWORD()
        if not self.ProcessIdToSessionId(os.getpid(), ctypes.byref(session)):
            raise FuzzFailure("ProcessIdToSessionId failed")
        return session.value

    def windows_of(self, pid):
        """(hwnd, tiêu đề, rộng, cao) của cửa sổ cấp cao đang mang cờ WS_VISIBLE của tiến trình.

        Trong session 0, IsWindowVisible luôn False vì desktop không hiển thị, nên đọc thẳng cờ.
        """
        found = []

        def visit(hwnd, _):
            owner = self.wintypes.DWORD()
            self.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
            if owner.value == pid and self.GetWindowLongW(hwnd, GWL_STYLE) & WS_VISIBLE:
                rect = self.wintypes.RECT()
                self.GetWindowRect(hwnd, ctypes.byref(rect))
                width, height = rect.right - rect.left, rect.bottom - rect.top
                if width >= MIN_WINDOW_POINTS[0] and height >= MIN_WINDOW_POINTS[1]:
                    buffer = ctypes.create_unicode_buffer(512)
                    self.GetWindowTextW(hwnd, buffer, 512)
                    found.append((int(hwnd), buffer.value, width, height))
            return True

        self.EnumWindows(self.EnumProc(visit), 0)
        return found

    def foreground_pid(self):
        hwnd = self.GetForegroundWindow()
        if not hwnd:
            return None
        owner = self.wintypes.DWORD()
        self.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        return owner.value

    def print_window(self, hwnd, width, height):
        """Ảnh cửa sổ thật (BGRA, từ trên xuống) bằng PrintWindow(PW_RENDERFULLCONTENT)."""
        header = (ctypes.c_uint32 * 10)(40, width, (-height) & 0xFFFFFFFF, 1 | (32 << 16), 0, 0, 0, 0, 0, 0)
        screen = self.GetDC(None)
        memory = self.CreateCompatibleDC(screen)
        bits = ctypes.c_void_p()
        bitmap = self.CreateDIBSection(memory, header, DIB_RGB_COLORS, ctypes.byref(bits), None, 0)
        try:
            if not bitmap or not bits.value:
                raise FuzzFailure("CreateDIBSection failed")
            previous = self.SelectObject(memory, bitmap)
            ok = self.PrintWindow(hwnd, memory, PW_RENDERFULLCONTENT)
            pixels = ctypes.string_at(bits.value, width * height * 4)
            self.SelectObject(memory, previous)
            if not ok:
                raise FuzzFailure("PrintWindow failed")
            return pixels
        finally:
            if bitmap:
                self.DeleteObject(bitmap)
            self.DeleteDC(memory)
            self.ReleaseDC(None, screen)


_API = None


def api():
    global _API
    if _API is None:
        _API = _Win32()
    return _API


def preflight(real_window_capture=False):
    if os.name != "nt":
        raise FuzzFailure("the Windows backend needs Windows")
    if not shutil.which("powershell"):
        raise FuzzFailure("powershell.exe is required for UI Automation")
    if real_window_capture and api().session_id() == 0:
        # Session 0 không có màn hình: mọi ảnh cửa sổ thật chỉ ra một màu, nên kiểm này vô nghĩa ở đó.
        raise FuzzFailure("--real-window-capture refuses to run in session 0 (no visible desktop, every "
                          "capture is one flat colour); run it from a signed-in desktop session")


class _Helper:
    """Tiến trình trợ lý UIA; mỗi lệnh chờ đúng một dòng JSON, quá hạn thì coi app đã treo."""

    def __init__(self, log_path):
        self.log = open(log_path, "wb")
        self.process = subprocess.Popen(
            ["powershell", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", str(HELPER)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.log,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        self.lines = queue.Queue()
        threading.Thread(target=self._pump, daemon=True).start()
        try:
            self._read(HELPER_START_TIMEOUT, "start")
        except BaseException:
            # Helper không lên (hay lượt bị dừng giữa chừng): không để powershell chạy mồ côi.
            self.process.kill()
            self.process.wait(timeout=10)
            self.log.close()
            raise

    def _pump(self):
        for raw in self.process.stdout:
            self.lines.put(raw.decode("ascii", errors="replace").strip())
        self.lines.put(None)

    def _read(self, timeout, command):
        try:
            line = self.lines.get(timeout=timeout)
        except queue.Empty:
            raise FuzzFailure(f"UI Automation did not answer {command!r} within {timeout:.0f}s "
                              "(hung UI thread?)") from None
        if line is None:
            raise FuzzFailure("the UI Automation helper exited")
        try:
            reply = json.loads(line)
        except ValueError:
            raise FuzzFailure(f"the UI Automation helper wrote {line[:200]!r}") from None
        return reply

    def request(self, command):
        self.process.stdin.write((command + "\n").encode("ascii"))
        self.process.stdin.flush()
        return self._read(HELPER_TIMEOUT, command.split(" ", 1)[0])

    def close(self):
        try:
            self.process.stdin.write(b"quit\n")
            self.process.stdin.flush()
            self.process.wait(timeout=10)
        except (OSError, subprocess.TimeoutExpired):
            self.process.kill()
            self.process.wait(timeout=10)
        self.log.close()


class Backend:
    """Một tiến trình CrossDesk kiểm thử chạy thẳng từ thư mục build (để DLL bên cạnh được nạp)."""

    def __init__(self, binary, profile, work, out, real_window_capture=False):
        self.out = Path(out)
        self.out.mkdir(parents=True, exist_ok=True)
        self.stdout_path = self.out / "stdout.txt"
        self.stderr_path = self.out / "stderr.txt"
        self.binary = Path(binary).resolve()
        self.profile = Path(profile)
        self.real_window_capture = real_window_capture
        self.frame_token = 0
        env = dict(os.environ)
        env["CROSSDESK_TEST_PROFILE"] = str(profile)
        info = subprocess.STARTUPINFO()
        # Cửa sổ đầu tiên hiện mà không được kích hoạt; check_health vẫn bắt nếu app tự giành focus.
        info.dwFlags |= STARTF_USESHOWWINDOW
        info.wShowWindow = SW_SHOWNOACTIVATE
        # Khi fuzzer chạy từ console đang đứng trước, tiến trình con được quyền SetForegroundWindow;
        # khoá lại ở mọi chế độ chụp để bản kiểm thử không lấy focus của người dùng. Lớp chặn chính nằm
        # trong app (hook WH_CBT của hồ sơ kiểm thử); khoá này chỉ là lớp thứ hai, và ở session 0
        # không có tiến trình nào đứng trước nên lời gọi trả về 0 mà không hại gì.
        self.locked_foreground = bool(api().LockSetForegroundWindow(LSFW_LOCK))
        self.helper = None
        self.process = None
        try:
            self.helper = _Helper(Path(work) / "uia-helper.log")
            self.started = time.time()
            with open(self.stdout_path, "wb") as stdout, open(self.stderr_path, "wb") as stderr:
                self.process = subprocess.Popen([str(self.binary)], cwd=str(self.binary.parent), env=env,
                                                stdin=subprocess.DEVNULL, stdout=stdout, stderr=stderr,
                                                startupinfo=info, creationflags=CREATE_NEW_PROCESS_GROUP)
            self.pid = self.process.pid
        except BaseException:
            # Khởi động hỏng (hay lượt bị dừng ngay lúc đó) thì run_language không có backend để stop():
            # tự dừng app nếu nó đã lên, trả helper và khoá focus.
            if self.process is not None:
                self.process.kill()
                self.process.wait(timeout=10)
            if self.helper is not None:
                self.helper.close()
            if self.locked_foreground:
                api().LockSetForegroundWindow(LSFW_UNLOCK)
            raise

    def exit_status(self):
        code = self.process.poll()
        return None if code is None else exit_label(code)

    def stop(self):
        """Dừng app; trả về lỗi khi app đã tự thoát trước khi được dừng."""
        status = self.exit_status()
        if status is None:
            self.process.kill()
            self.process.wait(timeout=10)
        self.helper.close()
        if self.locked_foreground:
            api().LockSetForegroundWindow(LSFW_UNLOCK)
        return None if status is None else f"the app exited before the run ended ({status})"

    def keep_logs(self, logs):
        if Path(logs).is_dir():
            shutil.copytree(logs, self.out / "app-logs", dirs_exist_ok=True)

    def windows(self):
        # Dựng cảnh hiện tại trước khi đọc cây UIA (xem docstring của module); ảnh bị bỏ đi.
        for path in self.export_frames().values():
            path.unlink(missing_ok=True)
        result = []
        for hwnd, title, _, _ in api().windows_of(self.pid):
            reply = self.helper.request(f"uia {hwnd}")
            if not reply.get("ok"):
                # Cửa sổ vừa đóng giữa hai lời gọi: bỏ qua, lần đọc sau sẽ thấy trạng thái mới.
                continue
            elements = elements_from_reply(hwnd, reply)
            elements.append(Element("close", "Close", True, ("close", hwnd)))
            result.append(Window(title, elements, hwnd))
        return result

    def press(self, element):
        kind, value = element.handle
        if kind == "close":
            if not api().PostMessageW(value, WM_CLOSE, 0, 0):
                raise FuzzFailure(f"WM_CLOSE to window {value} failed")
            return
        reply = self.helper.request(f"press {value}")
        if not reply.get("ok"):
            raise FuzzFailure(f"pressing {element.role} '{element.name}' failed: {reply.get('error')}")

    def set_text(self, element, text):
        encoded = base64.b64encode(text.encode("utf-8")).decode("ascii")
        reply = self.helper.request(f"set {element.handle[1]} {encoded}")
        if not reply.get("ok"):
            raise FuzzFailure(f"setting the text of {element.role} '{element.name}' failed: {reply.get('error')}")

    def resize(self, window, width, height):
        flags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER
        if not api().SetWindowPos(window.handle, None, 0, 0, width, height, flags):
            raise FuzzFailure(f"resizing {window.title!r} failed")
        for hwnd, _, actual_width, actual_height in api().windows_of(self.pid):
            if hwnd == window.handle:
                return actual_width, actual_height
        raise FuzzFailure(f"{window.title!r} disappeared after resizing")

    def app_is_frontmost(self):
        return api().foreground_pid() == self.pid

    def export_frames(self):
        """Yêu cầu app xuất ảnh dựng (test_frame_export) với số thứ tự mới; trả về {"main"/"hub": tệp BMP}."""
        self.frame_token += 1
        token = str(self.frame_token)
        frames = self.profile / "frames"
        temporary = self.profile / "frame-request.tmp"
        temporary.write_text(token, encoding="ascii")
        os.replace(temporary, self.profile / "frame-request")
        deadline = time.monotonic() + FRAME_TIMEOUT
        while not (frames / f"{token}.done").exists():
            if (frames / f"{token}.failed").exists():
                raise FuzzFailure("the app could not render a frame of one of its visible windows")
            status = self.exit_status()
            if status is not None:
                raise FuzzFailure(f"the app exited ({status})")
            if time.monotonic() >= deadline:
                raise FuzzFailure(f"the app did not export a rendered frame within {FRAME_TIMEOUT:.0f}s")
            time.sleep(POLL_SECONDS)
        (frames / f"{token}.done").unlink(missing_ok=True)
        return {kind: frames / f"{kind}-{token}.bmp" for kind in ("main", "hub")
                if (frames / f"{kind}-{token}.bmp").exists()}

    def rendered_frames(self, titles):
        """Ảnh dựng của mọi cửa sổ đang hiện, gắn nhãn bằng tiêu đề cửa sổ tương ứng."""
        labels = frame_titles(titles)
        result = []
        for kind, path in self.export_frames().items():
            try:
                width, height, pixels = read_bmp(path.read_bytes())
            except ValueError as error:
                raise FuzzFailure(f"cannot read the rendered frame of {kind}: {error}") from error
            finally:
                path.unlink(missing_ok=True)
            # Ảnh dựng không có thanh tiêu đề của hệ điều hành; scale 0 để colour_stats không cắt phần đầu.
            result.append(Capture(labels[kind], width, height, pixels, 0.0))
        return result

    def captures(self):
        records = api().windows_of(self.pid)
        frames = self.rendered_frames([title for _, title, _, _ in records])
        rendered = sorted(capture.label for capture in frames)
        visible = sorted(frame_titles([title for _, title, _, _ in records]).get(
            "main" if title == MAIN_TITLE else "hub") for _, title, _, _ in records)
        if rendered != visible:
            raise FuzzFailure(f"visible windows {visible} but rendered frames for {rendered}")
        if not self.real_window_capture:
            return frames
        real = []
        for hwnd, title, width, height in records:
            real.append(Capture(title, width, height, api().print_window(hwnd, width, height)))
        for capture in frames:
            capture.label += " (rendered)"
        return real + frames

    def crash_reports(self):
        """Báo cáo WER mới (từ lúc khởi động) có AppPath trỏ đúng binary của lượt này."""
        found = []
        prefix = f"AppCrash_{self.binary.name}".lower()
        for directory in crash_directories():
            try:
                entries = [entry for entry in directory.iterdir() if entry.name.lower().startswith(prefix)]
            except OSError:
                continue
            for entry in entries:
                try:
                    if entry.stat().st_mtime < self.started - 1:
                        continue
                    text = (entry / "Report.wer").read_bytes().decode("utf-16", errors="replace")
                except OSError:
                    continue
                if report_matches(text, self.binary):
                    found.append(entry.name)
        return found
