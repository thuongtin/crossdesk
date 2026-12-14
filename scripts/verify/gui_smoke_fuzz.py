#!/usr/bin/env python3
"""Fuzzer GUI có seed: chạy bản build CrossDesk thật trong hồ sơ kiểm thử riêng và bấm UI qua accessibility.

Mỗi ngôn ngữ là một lượt khởi động riêng với CROSSDESK_TEST_PROFILE trỏ tới thư mục tạm (dữ liệu,
khoá một phiên bản và kho mật khẩu riêng, không chạm CrossDesk đã cài). Fuzzer chỉ bấm những thao
tác nằm trong bảng màn hình bên dưới, chọn bằng random.Random(seed), nên cùng seed và cùng phản ứng
của app cho cùng chuỗi thao tác. Sau mỗi bước, lượt chạy hỏng khi:
  - tiến trình thoát hay có báo cáo crash mới;
  - stderr, stdout hay log của app có dòng chết (FATAL_PATTERNS);
  - app giành focus (thành app đứng trước);
  - một cửa sổ đang hiện trong suốt, trắng hoặc một màu (ảnh chụp riêng cửa sổ đó);
  - màn hình sau thao tác không phải màn hình mong đợi.

Backend: macOS dùng Accessibility và ảnh chụp cửa sổ thật (gui_smoke_macos.py); Windows dùng UI
Automation và ảnh dựng do chính app xuất ra, chạy được cả trong session 0 qua ssh
(gui_smoke_windows.py). Xem docs/VERIFY.md, mục "Fuzzer GUI có seed". Ví dụ:
  python3 scripts/verify/gui_smoke_fuzz.py --binary build/macosx/arm64/release/crossdesk --seed 7
  python scripts/verify/gui_smoke_fuzz.py --binary build/windows/x64/release/crossdesk.exe --seed 7
"""

from __future__ import annotations

import argparse
import contextlib
import json
import os
import random
import re
import shutil
import signal
import struct
import sys
import tempfile
import time
import zlib
from dataclasses import dataclass, field
from pathlib import Path

# Kiểu dữ liệu dùng chung với hai backend nằm ở gui_smoke_types: chạy theo tên tệp thì module này là
# __main__, nên một FuzzFailure khai ở đây sẽ khác lớp FuzzFailure mà backend import về.
from gui_smoke_types import (  # noqa: F401
    MIN_WINDOW_POINTS, POLL_SECONDS, Capture, Element, FuzzFailure, Window, read_bmp)

ROOT = Path(__file__).resolve().parents[2]
CATALOG = ROOT / "localization" / "catalog.json"

# Giá trị khoá "language" trong config.ini (xem ConfigCenter::LanguageSettingValue).
LANGUAGE_SETTINGS = {"en": 1, "vi": 11}

# Dòng cho thấy app đã chết hoặc hỏng bộ nhớ; log bình thường khi không có mạng chỉ có info/warning.
FATAL_PATTERNS = re.compile(
    r"\[critical\]|panicked at|libc\+\+abi|terminating due to uncaught exception|Assertion failed"
    r"|Segmentation fault|EXC_BAD_ACCESS|SIGSEGV|SIGABRT|AddressSanitizer|UndefinedBehaviorSanitizer"
    r"|runtime error: ")

# Cửa sổ được xem là trống khi một màu chiếm từ ngưỡng này trở lên, hoặc có quá ít màu (màu
# đếm sau khi lượng tử hoá 5 bit mỗi kênh). Đo trên ảnh thật: màn hình nghèo nội dung nhất là
# DeskHub chưa có thiết bị, một màu chiếm 98,7% với 61 màu ở 960x720; phóng tới 1400x900 thì
# phần chữ còn khoảng 0,7%. Cửa sổ chưa vẽ gì chỉ có một màu nền cộng vài điểm khử răng cưa ở góc.
BLANK_DOMINANT_FRACTION = 0.999
BLANK_MIN_COLOURS = 12
# Bỏ thanh tiêu đề do hệ điều hành vẽ (đơn vị điểm), để cửa sổ trắng có tiêu đề vẫn bị bắt.
TITLE_BAR_POINTS = 40

EXPECT_TIMEOUT = 4.0
START_TIMEOUT = 40.0
# Slint bỏ im lặng một thao tác accessibility khi thành phần chứa phần tử vừa được dựng lại (id cũ không còn
# trong cây), dù hệ điều hành đã báo thao tác thành công; chuột thật không gặp chuyện này. Máy càng bận thì
# khoảng hở giữa lúc đọc cây và lúc bấm càng rộng. Mỗi lượt chỉ được bấm lại ngần này lần, để nút hay bị bỏ
# thật trong app vẫn làm lượt chạy trượt.
MAX_REPEATED_PRESSES = 2
SETTLE_SECONDS = 0.5

MAIN_WINDOW = "main"
HUB_WINDOW = "hub"
ANY_SCREEN = "*"
CLOSED = "closed"


@dataclass(frozen=True)
class Action:
    kind: str  # press, connect, resize, close
    role: str = ""
    label: str = ""
    expect: str = ANY_SCREEN
    prefix: bool = False
    window: str = ""  # cửa sổ phải có màn hình expect; rỗng là chính cửa sổ đang thao tác

    def describe(self):
        if self.kind in ("press", "connect"):
            return f"{self.kind} {self.role} '{self.label}'"
        return self.kind


@dataclass(frozen=True)
class Screen:
    name: str
    window: str
    marker: tuple  # (vai trò, nhãn tiếng Anh) hoặc (vai trò, nhãn, True) khi khớp tiền tố
    actions: tuple


def press(role, label, expect=ANY_SCREEN, prefix=False, window=""):
    return Action("press", role, label, expect, prefix, window)


# Bảng màn hình: phát hiện theo thứ tự (cụ thể trước, màn hình nền sau cùng) vì phần tử của màn hình
# nền vẫn nằm trong cây accessibility khi hộp thoại mở. Chỉ thao tác của màn hình hiện tại được chọn.
# Cố ý không có: Copy diagnostics (ghi clipboard thật), Export diagnostic logs (hộp thoại lưu tệp),
# Check for updates (ra mạng), liên kết ngoài (mở trình duyệt), Fullscreen (tạo Space mới), nút cấp
# quyền hệ thống, Save trong Change password, và combobox (không có thao tác AXPress).
SCREENS = (
    Screen("permissions", MAIN_WINDOW, ("button", "Later"), (press("button", "Later", "home"),)),
    Screen("about-page", MAIN_WINDOW, ("button", "Back"), (press("button", "Back", "about"),)),
    Screen("about", MAIN_WINDOW, ("button", "Check for updates"), (
        press("button", "Close", "home"),
        press("button", "Confirm", "home"),
        press("button", "Software license", "about-page", prefix=True),
        press("button", "Open-source components", "about-page"),
        press("button", "Source code and build instructions", "about-page"),
    )),
    Screen("notice", MAIN_WINDOW, ("button", "Confirm"), (press("button", "Confirm", "home"),)),
    Screen("menu", MAIN_WINDOW, ("button", "Feedback & suggestions"), (
        press("button", "Settings", "settings"),
        press("button", "Messages", "messages"),
        press("button", "About", "about"),
        press("button", "Feedback & suggestions", "feedback"),
    )),
    Screen("settings", MAIN_WINDOW, ("tab", "General"), (
        press("tab", "General", "settings"),
        press("tab", "DeskHub", "settings"),
        press("switch", "Immersive fullscreen", "settings"),
        press("switch", "Low-load encoding", "settings"),
        press("switch", "Pause video when minimized", "settings"),
        press("button", "Cancel", "home"),
        press("button", "Save", "home"),
    )),
    Screen("messages", MAIN_WINDOW, ("button", "Mark all as read"), (press("button", "Close", "home"),)),
    Screen("feedback", MAIN_WINDOW, ("text", "Feedback & suggestions"), (press("button", "Close", "home"),)),
    Screen("password", MAIN_WINDOW, ("text", "Enter a six-character password:"),
           (press("button", "Cancel", "home"),)),
    Screen("home", MAIN_WINDOW, ("button", "More"), (
        press("button", "More", "menu"),
        press("button", "Show password", "home"),
        press("button", "Hide password", "home"),
        press("button", "Refresh random password"),
        press("button", "Change password", "password"),
        press("switch", "Incoming", "home"),
        press("switch", "View only", "home"),
        Action("connect", "button", "Connect"),
        press("button", "Reconnect"),
        # Cửa sổ DeskHub đã mở thì giữ nguyên màn hình đang có của nó, nên chỉ đòi cửa sổ có mặt.
        press("button", "DeskHub", ANY_SCREEN, window=HUB_WINDOW),
    )),
    Screen("hub-add-dialog", HUB_WINDOW, ("text", "Add device"), (
        press("button", "Cancel", "hub"),
        press("switch", "Remember password", "hub-add-dialog"),
    )),
    Screen("hub-network", HUB_WINDOW, ("text", "Device network status"), (press("button", "Close", "hub"),)),
    Screen("hub-add-menu", HUB_WINDOW, ("button", "Add by device ID"),
           (press("button", "Add by device ID", "hub-add-dialog"),)),
    Screen("hub-select", HUB_WINDOW, ("button", "Done"), (
        press("button", "Done", "hub"),
        press("button", "Select all", "hub-select"),
    )),
    Screen("hub", HUB_WINDOW, ("button", "Network"), (
        press("button", "Add", "hub-add-menu"),
        press("button", "Select", "hub-select"),
        press("button", "Compact", "hub"),
        press("button", "Exit compact", "hub"),
        press("button", "Network", "hub-network"),
        Action("resize", expect="hub"),
        Action("close", "close", expect=CLOSED),
    )),
)
SCREEN_BY_NAME = {screen.name: screen for screen in SCREENS}


class Labels:
    """Nhãn hiển thị của một nhãn tiếng Anh trong ngôn ngữ đang chạy, tra từ localization/catalog.json."""

    def __init__(self, language, catalog=None):
        self.language = language
        if catalog is None:
            catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
        self.by_english = {}
        for entry in catalog.get("strings", {}).values():
            english = entry.get("en")
            translated = entry.get(language)
            if english and translated:
                self.by_english.setdefault(english, set()).add(translated)

    def __call__(self, english):
        # Vòng không phải tiếng Anh chỉ nhận bản dịch, để app lỡ hiện tiếng Anh (như khi lần mở
        # đầu tiên bỏ qua ngôn ngữ trong config.ini) thì màn hình không khớp và lượt chạy hỏng.
        # Nhãn chưa có bản dịch thì app hiện chữ tiếng Anh, nên khi đó nhận nhãn gốc.
        translated = self.by_english.get(english)
        if self.language == "en" or not translated:
            return {english}
        return translated


def matches(element, role, names, prefix=False):
    """role là một vai trò hoặc tập vai trò được nhận (xem ROLE_ALIASES của backend)."""
    if element.role not in ({role} if isinstance(role, str) else role):
        return False
    name = element.name.strip()
    if prefix:
        return any(name.startswith(item) for item in names)
    return name in names


def find(window, role, names, prefix=False, enabled_only=False):
    return [element for element in window.elements
            if matches(element, role, names, prefix) and (element.enabled or not enabled_only)]


def window_kind(window, labels):
    title = window.title.strip()
    if title == "CrossDesk":
        return MAIN_WINDOW
    if any(title == f"CrossDesk {name}" for name in labels("DeskHub")):
        return HUB_WINDOW
    return None


def detect_screen(kind, window, labels):
    for screen in SCREENS:
        if screen.window != kind:
            continue
        role, label, *rest = screen.marker
        if find(window, role, labels(label), prefix=bool(rest and rest[0])):
            return screen
    return None


def classify(windows, labels):
    """Trả về {loại cửa sổ: (Window, Screen)}; cửa sổ lạ hay màn hình lạ làm lượt chạy hỏng."""
    states = {}
    for window in windows:
        kind = window_kind(window, labels)
        if kind is None:
            raise FuzzFailure(f"unexpected window titled {window.title!r}")
        if kind in states:
            raise FuzzFailure(f"two {kind} windows are open")
        screen = detect_screen(kind, window, labels)
        if screen is None and labels.language != "en" and detect_screen(kind, window, lambda text: {text}):
            raise FuzzFailure(f"the {kind} window shows English text instead of {labels.language!r}")
        if screen is None:
            visible = sorted({f"{item.role}:{item.name}" for item in window.elements if item.name})[:12]
            raise FuzzFailure(f"unknown screen in the {kind} window (visible: {', '.join(visible) or '-'})")
        states[kind] = (window, screen)
    return states


def candidates(states, labels, aliases=None):
    """Mọi thao tác làm được lúc này, theo thứ tự cố định để seed cho cùng lựa chọn.

    aliases: vai trò thay thế mà backend dùng cho một vai trò của bảng (ví dụ công tắc thành nút).
    """
    result = []
    for kind in (MAIN_WINDOW, HUB_WINDOW):
        if kind not in states:
            continue
        window, screen = states[kind]
        for action in screen.actions:
            if action.kind == "resize":
                result.append((kind, action, None))
                continue
            if action.kind == "close":
                hits = [element for element in window.elements if element.role == "close" and element.enabled]
            else:
                roles = {action.role, *(aliases or {}).get(action.role, ())}
                hits = find(window, roles, labels(action.label), action.prefix, enabled_only=True)
            if hits:
                result.append((kind, action, hits[0]))
    return result


def fake_remote_id(rng):
    """ID chín chữ số giả cho ô Remote ID; app không có máy chủ thật nên không nối tới đâu."""
    return "".join(str(rng.randrange(10)) for _ in range(9))


# Kích thước cửa sổ DeskHub khi resize: từ mức tối thiểu tới vừa màn hình 1920x1080.
RESIZE_RANGE = ((640, 1400), (480, 900))
# Trọng số của thao tác dẫn tới màn hình chưa thăm, so với 1 cho mọi thao tác khác.
NEW_SCREEN_WEIGHT = 6


def colour_stats(capture):
    """(số điểm mẫu, tỉ lệ màu chiếm nhiều nhất, số màu, số điểm trong suốt) dưới thanh tiêu đề.

    Lấy mẫu khoảng 20.000 điểm theo lưới đều, lượng tử 5 bit mỗi kênh màu và 2 bit kênh alpha.
    """
    width, height, pixels = capture.width, capture.height, capture.pixels
    top = min(height - 1, int(TITLE_BAR_POINTS * capture.scale))
    step = max(1, int((width * (height - top) / 20000) ** 0.5))
    counts = {}
    transparent = samples = 0
    stride = width * 4
    for y in range(top, height, step):
        row = y * stride
        for x in range(0, width, step):
            offset = row + x * 4
            blue, green, red, alpha = pixels[offset], pixels[offset + 1], pixels[offset + 2], pixels[offset + 3]
            samples += 1
            if alpha == 0:
                transparent += 1
            key = (blue >> 3, green >> 3, red >> 3, alpha >> 6)
            counts[key] = counts.get(key, 0) + 1
    dominant = max(counts.values()) / samples if samples else 1.0
    return samples, dominant, len(counts), transparent


def blank_reason(capture):
    """Lý do ảnh cửa sổ là trống (chuỗi), hoặc None khi ảnh có nội dung.

    Trống khi cửa sổ có alpha 0, khi mọi điểm mẫu trong suốt, khi một màu chiếm từ
    BLANK_DOMINANT_FRACTION, hoặc khi có ít hơn BLANK_MIN_COLOURS màu.
    """
    if capture.alpha <= 0:
        return "window alpha is 0 (transparent)"
    width, height, pixels = capture.width, capture.height, capture.pixels
    if width <= 0 or height <= 1 or len(pixels) < width * height * 4:
        return f"capture is empty or truncated ({width}x{height}, {len(pixels)} bytes)"
    samples, dominant, colours, transparent = colour_stats(capture)
    if transparent == samples:
        return "every pixel is transparent"
    if dominant >= BLANK_DOMINANT_FRACTION:
        return f"one colour covers {dominant:.1%} of the window"
    if colours < BLANK_MIN_COLOURS:
        return f"only {colours} colour(s) in the window"
    return None


def write_png(path, capture):
    """Ghi ảnh BGRA thành PNG RGBA (bộ lọc 0, zlib) để lưu bằng chứng; không cần thư viện ngoài."""
    data = bytearray(capture.pixels[:capture.width * capture.height * 4])
    data[0::4], data[2::4] = data[2::4], data[0::4]
    stride = capture.width * 4
    raw = b"".join(b"\x00" + bytes(data[row * stride:(row + 1) * stride]) for row in range(capture.height))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", capture.width, capture.height, 8, 6, 0, 0, 0)
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 6))
                           + chunk(b"IEND", b""))


def make_profile(root, language):
    """Tạo thư mục hồ sơ kiểm thử 0700 với cấu hình không ra mạng và ngôn ngữ đã chọn."""
    root = Path(root)
    root.mkdir(mode=0o700, parents=True)
    os.chmod(root, 0o700)
    cache = root / "cache"
    cache.mkdir(mode=0o700)
    settings = {
        # Máy chủ báo hiệu trỏ vào cổng discard của máy này: app ở trạng thái offline, không ra mạng.
        "enable_self_hosted": "true",
        "signal_server_host": "127.0.0.1",
        "signal_server_port": "9",
        "enable_ip_direct": "false",
        "enable_daemon": "false",
        "enable_autostart": "false",
        "language": str(LANGUAGE_SETTINGS[language]),
    }
    lines = ["[Settings]"] + [f"{key} = {value}" for key, value in settings.items()]
    (cache / "config.ini").write_text("\n".join(lines) + "\n", encoding="utf-8")
    return root


@dataclass
class LogWatch:
    """Đọc phần mới của các tệp log sau mỗi bước và trả về dòng khớp FATAL_PATTERNS."""

    paths: list
    offsets: dict = field(default_factory=dict)

    def scan(self):
        found = []
        for path in self.paths:
            for candidate in sorted(Path(path).parent.glob(Path(path).name)) if "*" in str(path) else [Path(path)]:
                try:
                    with open(candidate, "rb") as handle:
                        handle.seek(self.offsets.get(candidate, 0))
                        chunk = handle.read()
                        self.offsets[candidate] = handle.tell()
                except OSError:
                    continue
                for line in chunk.decode("utf-8", errors="replace").splitlines():
                    if FATAL_PATTERNS.search(line):
                        found.append(f"{candidate.name}: {line.strip()[:200]}")
        return found


class Run:
    """Một lượt fuzz trên một tiến trình đã khởi động; backend lo phần phụ thuộc hệ điều hành."""

    def __init__(self, backend, labels, rng, out, logs, trace, aliases=None):
        self.backend = backend
        self.aliases = aliases
        self.labels = labels
        self.rng = rng
        self.out = Path(out)
        self.logs = logs
        self.trace = trace
        self.seen = set()
        self.visited = set()
        self.repeated_presses = 0

    def snapshot(self):
        return classify(self.backend.windows(), self.labels)

    def wait_for(self, predicate, timeout):
        """Chờ tới khi predicate(states) đúng; trả về (states, None) hoặc (None, mô tả lần đọc cuối)."""
        deadline = time.monotonic() + timeout
        last = "nothing readable"
        while True:
            self.check_alive()
            try:
                states = self.snapshot()
                if predicate(states):
                    return states, None
                last = describe(states)
            except FuzzFailure as error:
                last = str(error)
            if time.monotonic() >= deadline:
                return None, last
            time.sleep(POLL_SECONDS)

    def check_alive(self):
        status = self.backend.exit_status()
        if status is not None:
            raise FuzzFailure(f"the app exited ({status})")

    def check_health(self, step):
        self.check_alive()
        fatal = self.logs.scan()
        if fatal:
            raise FuzzFailure("fatal output: " + " | ".join(fatal[:3]))
        crashes = self.backend.crash_reports()
        if crashes:
            raise FuzzFailure("new crash report(s): " + ", ".join(crashes))
        if self.backend.app_is_frontmost():
            raise FuzzFailure("the app took focus (it became the frontmost app)")
        captures = self.backend.captures()
        if not captures:
            raise FuzzFailure("no visible window of the app to capture")
        for capture in captures:
            reason = blank_reason(capture)
            if reason:
                path = self.out / f"blank-step{step:03d}-{safe_name(capture.label)}.png"
                if capture.width > 0 and capture.height > 0 and len(capture.pixels) >= capture.width * capture.height * 4:
                    write_png(path, capture)
                raise FuzzFailure(f"window {capture.label!r} is blank: {reason}")
        return captures

    def save_new_screens(self, states, captures):
        """Lưu ảnh lần đầu gặp mỗi màn hình, làm bằng chứng cho người đọc lượt chạy."""
        by_label = {capture.label: capture for capture in captures}
        for kind, (window, screen) in states.items():
            key = f"{self.labels.language}-{kind}-{screen.name}"
            capture = by_label.get(window.title)
            if key in self.seen or capture is None:
                continue
            self.seen.add(key)
            write_png(self.out / f"{safe_name(key)}.png", capture)

    def start(self):
        states, last = self.wait_for(lambda states: MAIN_WINDOW in states, START_TIMEOUT)
        if states is None:
            raise FuzzFailure(f"the main window did not appear within {START_TIMEOUT:.0f}s (last seen: {last})")
        time.sleep(SETTLE_SECONDS)
        captures = self.check_health(0)
        self.save_new_screens(self.snapshot(), captures)

    def step(self, number):
        states = self.snapshot()
        self.visited.update((kind, screen.name) for kind, (_, screen) in states.items())
        options = candidates(states, self.labels, self.aliases)
        if not options:
            raise FuzzFailure(f"no action is available on {describe(states)}")
        # Thao tác dẫn tới màn hình chưa thăm được chọn nhiều hơn, để vài chục bước đã đi qua
        # Settings, tin nhắn, góp ý...; trọng số chỉ phụ thuộc lịch sử nên seed vẫn tất định.
        weights = [NEW_SCREEN_WEIGHT if (action.window or kind, action.expect) not in self.visited
                   and action.expect not in (ANY_SCREEN, CLOSED) else 1
                   for kind, action, _ in options]
        kind, action, element = self.rng.choices(options, weights)[0]
        window, screen = states[kind]
        detail = self.perform(kind, window, action, element)
        line = f"step {number:03d} {kind}:{screen.name} {action.describe()}{detail}"
        self.trace.append(line)
        print(line, flush=True)
        after = self.expect(kind, action, screen)
        captures = self.check_health(number)
        self.save_new_screens(after, captures)

    def perform(self, kind, window, action, element):
        if action.kind == "resize":
            (low_w, high_w), (low_h, high_h) = RESIZE_RANGE
            width, height = self.rng.randint(low_w, high_w), self.rng.randint(low_h, high_h)
            actual = self.backend.resize(window, width, height)
            return f" to {width}x{height} (now {actual[0]}x{actual[1]})"
        if action.kind == "connect":
            fields = find(window, "field", self.labels("Remote ID"))
            if not fields:
                raise FuzzFailure("the Remote ID field is missing")
            self.backend.set_text(fields[0], fake_remote_id(self.rng))
        self.backend.press(element)
        return ""

    def expect(self, kind, action, screen):
        target_window = action.window or kind
        if action.expect == ANY_SCREEN:
            time.sleep(SETTLE_SECONDS)
            states, last = self.wait_for(lambda states: target_window in states, EXPECT_TIMEOUT)
        elif action.expect == CLOSED:
            states, last = self.wait_for(lambda states: target_window not in states, EXPECT_TIMEOUT)
        else:
            def arrived(states):
                return target_window in states and states[target_window][1].name == action.expect
            states, last = self.wait_for(arrived, EXPECT_TIMEOUT)
            if states is None and self.press_again(kind, action, screen):
                states, last = self.wait_for(arrived, EXPECT_TIMEOUT)
        if states is None:
            raise FuzzFailure(f"after {action.describe()} on {kind}:{screen.name} expected "
                              f"{target_window}:{action.expect}, got {last}")
        return states

    def press_again(self, kind, action, screen):
        """Bấm lại một lần khi cú bấm đầu không đổi gì; trả về False nếu không được phép bấm lại.

        Phần tử được tìm lại trong lần đọc mới, vì cú bấm trước mất đúng do phần tử cũ không còn trong cây.
        """
        if action.kind != "press" or self.repeated_presses >= MAX_REPEATED_PRESSES:
            return False
        states = self.snapshot()
        if kind not in states or states[kind][1].name != screen.name:
            return False
        fresh = [element for found_kind, found, element in candidates(states, self.labels, self.aliases)
                 if (found_kind, found) == (kind, action)]
        if not fresh:
            return False
        self.repeated_presses += 1
        self.trace[-1] += " (no effect, pressed once more)"
        print(self.trace[-1], flush=True)
        self.backend.press(fresh[0])
        return True


def describe(states):
    return ", ".join(f"{kind}:{screen.name}" for kind, (_, screen) in states.items()) or "no window"


def safe_name(text):
    return re.sub(r"[^A-Za-z0-9_.-]+", "-", text).strip("-") or "window"


class FuzzStopped(BaseException):
    """Lượt fuzz bị dừng từ ngoài (cổng quá giờ). BaseException để không bị nuốt như một lỗi thường."""


class _StopState:
    """armed: đang ở vùng interruptible(); pending: tên tín hiệu dừng tới ngoài vùng đó, chưa báo."""

    armed = False
    pending = None


STOP = _StopState()


def stop_on_signals():
    """SIGTERM (CTRL_BREAK trên Windows) thành FuzzStopped, để các khối finally dừng app và helper.

    Tín hiệu chỉ cắt ngang trong vùng interruptible() (chờ app, chờ helper, các bước fuzz). Tới lúc
    khác, nhất là khi đang dừng app và helper, nó chỉ được ghi lại: cắt ngang việc dọn dẹp sẽ để app
    hoặc helper chạy tiếp sau khi fuzzer thoát. raise_pending() báo nó sau khi dọn xong.
    Trả về handler cũ theo số tín hiệu để main() đặt lại khi xong.
    """
    numbers = [getattr(signal, name) for name in ("SIGTERM", "SIGBREAK") if hasattr(signal, name)]
    STOP.armed = False
    STOP.pending = None

    def stop(number, frame):
        # Tín hiệu lặp lại không được cắt ngang việc dọn dẹp đang chạy.
        for other in numbers:
            signal.signal(other, signal.SIG_IGN)
        name = signal.Signals(number).name
        if STOP.armed:
            STOP.armed = False
            raise FuzzStopped(name)
        STOP.pending = name

    return {number: signal.signal(number, stop) for number in numbers}


def raise_pending():
    """Báo tín hiệu dừng đã tới ngoài vùng interruptible(), sau khi việc dọn dẹp đã chạy hết."""
    if STOP.pending is not None:
        name, STOP.pending = STOP.pending, None
        raise FuzzStopped(name)


@contextlib.contextmanager
def interruptible():
    """Vùng mà tín hiệu dừng được cắt ngang ngay. Phải đóng trước khi bắt đầu dọn dẹp."""
    raise_pending()
    STOP.armed = True
    try:
        yield
    finally:
        STOP.armed = False


def load_backend(platform=None):
    platform = platform or sys.platform
    if platform == "darwin":
        import gui_smoke_macos as backend_module
        return backend_module
    if platform == "win32":
        import gui_smoke_windows as backend_module
        return backend_module
    raise FuzzFailure(f"no GUI backend for {platform}: the fuzzer runs on macOS and Windows (see docs/VERIFY.md)")


def run_language(binary, language, seed, steps, out, backend_module, options=None, work_root=None):
    """Một lượt: dựng hồ sơ, khởi động app, fuzz, rồi dừng app và xoá hồ sơ. Trả về (vết, lỗi hoặc None)."""
    work = Path(tempfile.mkdtemp(prefix="crossdesk-gui-smoke-", dir=work_root)).resolve()
    trace = [f"language {language} seed {seed}"]
    print(trace[0], flush=True)
    backend = None
    failure = None
    try:
        with interruptible():
            profile = make_profile(work / "profile", language)
            backend = backend_module.Backend(binary, profile, work, out / f"{language}-seed{seed}",
                                             **(options or {}))
            logs = LogWatch([backend.stdout_path, backend.stderr_path, profile / "logs" / "*.log"])
            aliases = getattr(backend_module, "ROLE_ALIASES", None)
            run = Run(backend, Labels(language), random.Random(seed), backend.out, logs, trace, aliases)
            run.start()
            for number in range(1, steps + 1):
                run.step(number)
            # Lần quét cuối sau khi tạm nghỉ: crash chậm vài trăm ms sau bước cuối vẫn bị bắt.
            time.sleep(SETTLE_SECONDS)
            run.check_health(steps + 1)
    except FuzzFailure as error:
        failure = str(error)
    finally:
        # Đã ra khỏi interruptible(): tín hiệu dừng tới lúc này chỉ được ghi lại, nên app và helper
        # luôn được dừng hết và hồ sơ luôn bị xoá trước khi lượt báo là đã bị dừng.
        if backend is not None:
            stop_problem = backend.stop()
            if stop_problem and failure is None:
                failure = stop_problem
            backend.keep_logs(work / "profile" / "logs")
        shutil.rmtree(work, ignore_errors=True)
    raise_pending()
    return trace, failure


def main(argv=None):
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--binary", required=True, help="CrossDesk build to launch (macOS: unbundled dev binary)")
    parser.add_argument("--seed", type=int, action="append", help="seed (repeatable, default 1)")
    parser.add_argument("--steps", type=int, default=40, help="UI actions per language and seed")
    parser.add_argument("--languages", default="en,vi", help="comma-separated: " + ", ".join(LANGUAGE_SETTINGS))
    parser.add_argument("--out", help="directory for traces, screenshots and logs (default: a new temp dir)")
    parser.add_argument("--work-root", help="directory for each run's profile and app copy (default: the temp "
                                            "dir); the release gate sweeps it when a run times out")
    parser.add_argument("--real-window-capture", action="store_true",
                        help="Windows, manual only: also capture the real window with PrintWindow; needs a "
                             "signed-in desktop session and refuses to run in session 0")
    args = parser.parse_args(argv)
    options = {}
    if args.real_window_capture:
        if sys.platform != "win32":
            parser.error("--real-window-capture is Windows only (macOS always captures the real window)")
        options["real_window_capture"] = True
    languages = [item.strip() for item in args.languages.split(",") if item.strip()]
    unknown = [item for item in languages if item not in LANGUAGE_SETTINGS]
    if unknown or not languages:
        parser.error(f"unsupported language(s): {', '.join(unknown) or '-'}")
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        parser.error(f"binary not found: {args.binary}")
    out = Path(args.out).resolve() if args.out else Path(tempfile.mkdtemp(prefix="crossdesk-gui-smoke-out-"))
    out.mkdir(parents=True, exist_ok=True)
    try:
        backend_module = load_backend()
        backend_module.preflight(**options)
    except FuzzFailure as error:
        print(f"GUI-SMOKE FAIL {error}")
        return 1
    failures = []
    previous_handlers = stop_on_signals()
    try:
        for seed in args.seed or [1]:
            for language in languages:
                # Tín hiệu dừng tới giữa hai lượt (lúc ghi vết) thì không khởi động lượt sau.
                raise_pending()
                trace, failure = run_language(binary, language, seed, args.steps, out, backend_module, options,
                                              args.work_root)
                (out / f"trace-{language}-seed{seed}.txt").write_text("\n".join(trace) + "\n", encoding="utf-8")
                if failure:
                    failures.append(f"{language} seed {seed} after {len(trace) - 1} step(s): {failure}")
                    print(f"GUI-SMOKE FAIL {failures[-1]}", flush=True)
                else:
                    print(f"GUI-SMOKE PASS {language} seed {seed}: {len(trace) - 1} step(s)", flush=True)
        raise_pending()
    except FuzzStopped as stopped:
        failures.append(f"stopped by {stopped} before the runs finished; the app was stopped and its profile removed")
        print(f"GUI-SMOKE FAIL {failures[-1]}", flush=True)
    finally:
        for number, handler in previous_handlers.items():
            if handler is not None:
                signal.signal(number, handler)
    print(f"GUI-SMOKE OUT {out}")
    print("GUI-SMOKE " + ("FAILED" if failures else "OK"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
