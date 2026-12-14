"""Test của fuzzer GUI (gui_smoke_fuzz.py) với một app giả, không cần build CrossDesk hay màn hình.

App giả là một máy trạng thái dựng từ chính bảng SCREENS: mỗi màn hình hiện dấu nhận dạng và các
nút của nó, bấm nút thì sang màn hình mà bảng mong đợi. Từng lỗi (app thoát, dòng chết trong log,
báo cáo crash, giành focus, cửa sổ trống, bấm không ăn, bản tiếng Việt hiện tiếng Anh) được bật
sau một số lần bấm để chứng minh lượt fuzz bắt được nó.
"""

import contextlib
import ctypes
import ctypes.util
import gc
import io
import os
import random
import runpy
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import textwrap
import time
import unittest
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import gui_smoke_fuzz as fuzz  # noqa: E402
import gui_smoke_gates as smoke_gates  # noqa: E402
import gui_smoke_macos as macos  # noqa: E402
import gui_smoke_windows as windows  # noqa: E402

# Bản dịch giả: mọi nhãn tiếng Anh dùng trong bảng màn hình thành "vi:" + nhãn, trừ một nhãn
# không có bản dịch (app hiện chữ tiếng Anh, fuzzer phải chấp nhận).
UNTRANSLATED = "Low-load encoding"


def english_labels():
    labels = {"DeskHub", "Remote ID"}
    for screen in fuzz.SCREENS:
        labels.add(screen.marker[1])
        labels.update(action.label for action in screen.actions if action.label)
    return labels


REAL_LABELS = fuzz.Labels

FAKE_CATALOG = {"strings": {f"key{index}": {"en": label, "vi": f"vi:{label}"}
                            for index, label in enumerate(sorted(english_labels() - {UNTRANSLATED}))}}


def bgra_pattern(width, height):
    """Ảnh có nhiều màu như một màn hình thật."""
    pixels = bytearray()
    for y in range(height):
        for x in range(width):
            pixels += bytes(((x * 4) & 0xFF, (y * 4) & 0xFF, ((x + y) * 2) & 0xFF, 255))
    return bytes(pixels)


def flat(width, height, colour=(255, 255, 255, 255)):
    return bytes(colour) * (width * height)


class FakeApp:
    """Backend giả theo giao diện của gui_smoke_macos.Backend và gui_smoke_windows.Backend.

    fault: tên lỗi cần gây ra; fault_after: số lần bấm trước khi lỗi xuất hiện.
    """

    def __init__(self, binary, profile, work, out, fault=None, fault_after=0, extra_window=None):
        self.out = Path(out)
        self.out.mkdir(parents=True, exist_ok=True)
        self.stdout_path = self.out / "stdout.txt"
        self.stderr_path = self.out / "stderr.txt"
        self.stdout_path.write_text("", encoding="utf-8")
        self.stderr_path.write_text("[info] started\n", encoding="utf-8")
        self.fault = fault
        self.fault_after = fault_after
        self.extra_window = extra_window
        self.presses = 0
        self.lost = False
        self.crash_checks = 0
        self.stopped = False
        # App giả đọc ngôn ngữ từ config.ini của hồ sơ, như app thật ở lần mở đầu.
        text = (Path(profile) / "cache" / "config.ini").read_text(encoding="utf-8")
        language = 11 if "language = 11" in text else 1
        self.vietnamese = language == 11 and fault != "english"
        self.screens = {fuzz.MAIN_WINDOW: "home", fuzz.HUB_WINDOW: None}

    def faulty(self, name):
        return self.fault == name and self.presses >= self.fault_after

    def text(self, english):
        if not self.vietnamese or english == UNTRANSLATED:
            return english
        return f"vi:{english}"

    def title(self, kind):
        return "CrossDesk" if kind == fuzz.MAIN_WINDOW else f"CrossDesk {self.text('DeskHub')}"

    def windows(self):
        result = []
        for kind, name in self.screens.items():
            if name is None:
                continue
            screen = fuzz.SCREEN_BY_NAME[name]
            elements = {(screen.marker[0], screen.marker[1]): None}
            for action in screen.actions:
                if action.kind == "close":
                    elements[("close", "")] = action
                elif action.kind != "resize":
                    elements[(action.role, action.label)] = action
            if name == "home":
                elements[("field", "Remote ID")] = None
            items = [fuzz.Element(role, self.text(label) if label else "", True, (kind, action))
                     for (role, label), action in elements.items()]
            result.append(fuzz.Window(self.title(kind), items, kind))
        if self.extra_window:
            result.append(fuzz.Window(self.extra_window, [], "extra"))
        return result

    def press(self, element):
        kind, action = element.handle
        self.presses += 1
        if action is None or self.faulty("ignore-presses"):
            return
        # "lose-one-press": đúng một cú bấm bị bỏ; "lose-hub-press": cú bấm bị bỏ là cú mở cửa sổ DeskHub;
        # "lose-first-presses": nút chuyển màn hình nào cũng phải bấm hai lần mới ăn. Chỉ tính cú bấm mà người
        # dùng thấy được kết quả: màn hình đích khác màn hình đang mở, hoặc cửa sổ đích chưa mở.
        opens_window = self.screens[action.window or kind] is None
        if opens_window or action.expect not in (fuzz.ANY_SCREEN, fuzz.CLOSED, self.screens[action.window or kind]):
            lose = (self.faulty("lose-one-press") or self.faulty("lose-first-presses")
                    or (self.faulty("lose-hub-press") and opens_window))
            if lose and not self.lost:
                self.lost = True
                return
            self.lost = self.fault != "lose-first-presses" and self.lost
        if action.window == fuzz.HUB_WINDOW:
            self.screens[fuzz.HUB_WINDOW] = self.screens[fuzz.HUB_WINDOW] or "hub"
        elif action.expect == fuzz.CLOSED:
            self.screens[kind] = None
        elif action.expect != fuzz.ANY_SCREEN:
            self.screens[kind] = action.expect
        if self.faulty("fatal"):
            with open(self.stderr_path, "a", encoding="utf-8") as handle:
                handle.write("[2026-12-14 10:00:00.000] [critical] renderer lost its device\n")

    def set_text(self, element, text):
        assert element.role == "field" and len(text) == 9 and text.isdigit()

    def resize(self, window, width, height):
        return width, height

    def exit_status(self):
        return "exit code 3" if self.faulty("exit") else None

    def crash_reports(self):
        # "late-crash": báo cáo crash chỉ xuất hiện sau fault_after lần hỏi, không phụ thuộc số lần bấm.
        self.crash_checks += 1
        late = self.fault == "late-crash" and self.crash_checks > self.fault_after
        return ["AppCrash_crossdesk_1"] if self.faulty("crash") or late else []

    def app_is_frontmost(self):
        return self.faulty("focus")

    def captures(self):
        result = []
        for window in self.windows():
            if self.faulty("blank"):
                pixels = flat(64, 64)
            elif self.faulty("few-colours"):
                # Ba dải màu: không màu nào chiếm 99,9%, nhưng quá ít màu để là một màn hình thật.
                pixels = b"".join(flat(64, 21 + (row == 0), colour) for row, colour in
                                  enumerate(((255, 255, 255, 255), (0, 0, 0, 255), (40, 90, 200, 255))))
            else:
                pixels = bgra_pattern(64, 64)
            alpha = 0.0 if self.faulty("transparent") else 1.0
            result.append(fuzz.Capture(window.title, 64, 64, pixels, 0.0, alpha))
        return [] if self.faulty("no-capture") else result

    def stop(self):
        self.stopped = True
        return None

    def keep_logs(self, logs):
        pass


def fast_timing():
    """Rút các khoảng chờ của fuzzer xuống vài mili giây để test chạy nhanh."""
    stack = contextlib.ExitStack()
    for name, value in (("START_TIMEOUT", 0.05), ("EXPECT_TIMEOUT", 0.05), ("SETTLE_SECONDS", 0.0),
                        ("POLL_SECONDS", 0.001)):
        stack.enter_context(mock.patch.object(fuzz, name, value))
    return stack


def run_fake(language="en", seed=1, steps=40, **fault):
    """Một lượt run_language trên app giả; trả về (vết, lỗi hoặc None)."""
    module = SimpleNamespace(Backend=lambda *args: FakeApp(*args, **fault), ROLE_ALIASES=None)
    with tempfile.TemporaryDirectory() as out, fast_timing(), \
            mock.patch.object(fuzz, "Labels", lambda name: REAL_LABELS(name, FAKE_CATALOG)), \
            contextlib.redirect_stdout(io.StringIO()):
        return fuzz.run_language(Path("crossdesk"), language, seed, steps, Path(out), module)


class FuzzRunTest(unittest.TestCase):
    def test_healthy_app_passes_in_both_languages(self):
        for language in ("en", "vi"):
            trace, failure = run_fake(language)
            self.assertIsNone(failure, language)
            self.assertEqual(len(trace), 41)
            self.assertTrue(trace[1].startswith("step 001 main:home "), trace[1])

    def test_same_seed_same_actions(self):
        first, _ = run_fake(seed=7)
        again, _ = run_fake(seed=7)
        other, _ = run_fake(seed=8)
        self.assertEqual(first, again)
        self.assertNotEqual(first[1:], other[1:])

    def test_seeds_reach_most_screens(self):
        visited = set()
        for seed in (1, 2, 3):
            trace, failure = run_fake(seed=seed)
            self.assertIsNone(failure)
            visited.update(line.split()[2] for line in trace[1:])
        # Ba seed x 40 bước như cổng kiểm đi qua phần lớn bảng màn hình, cả hai cửa sổ.
        self.assertGreaterEqual(len(visited), 12, sorted(visited))
        self.assertIn("main:settings", visited)
        self.assertIn("hub:hub", visited)

    def assert_caught(self, expected, language="en", **fault):
        trace, failure = run_fake(language, **fault)
        self.assertIsNotNone(failure, f"{fault} was not caught")
        self.assertIn(expected, failure)
        return trace

    def test_exit_is_caught(self):
        self.assert_caught("the app exited (exit code 3)", fault="exit", fault_after=3)

    def test_fatal_log_line_is_caught(self):
        self.assert_caught("fatal output: stderr.txt: [2026-12-14", fault="fatal", fault_after=2)

    def test_crash_report_is_caught(self):
        self.assert_caught("new crash report(s): AppCrash_crossdesk_1", fault="crash", fault_after=4)

    def test_taking_focus_is_caught(self):
        self.assert_caught("the app took focus", fault="focus", fault_after=5)

    def test_blank_window_is_caught(self):
        self.assert_caught("is blank: one colour covers 100.0%", fault="blank", fault_after=2)

    def test_window_with_few_colours_is_caught(self):
        self.assert_caught("is blank: only 3 colour(s)", fault="few-colours", fault_after=2)

    def test_transparent_window_is_caught(self):
        self.assert_caught("is blank: window alpha is 0", fault="transparent", fault_after=1)

    def test_missing_capture_is_caught(self):
        self.assert_caught("no visible window of the app to capture", fault="no-capture", fault_after=1)

    def test_press_that_does_nothing_is_caught(self):
        self.assert_caught("expected main:", fault="ignore-presses")

    def test_one_lost_press_is_repeated_and_shown_in_the_trace(self):
        """Slint bỏ im lặng cú bấm vào một phần tử vừa được dựng lại: bấm lại một lần, vết ghi rõ bước nào."""
        for seed in range(1, 6):
            plain, _ = run_fake(seed=seed)
            trace, failure = run_fake(seed=seed, fault="lose-one-press", fault_after=2)
            self.assertIsNone(failure, seed)
            repeated = [line for line in trace if line.endswith(" (no effect, pressed once more)")]
            self.assertEqual(len(repeated), 1, trace)
            # Bấm lại không đổi chuỗi thao tác của seed và không tính là một bước mới.
            self.assertEqual([line.replace(" (no effect, pressed once more)", "") for line in trace], plain)

    def test_a_lost_press_that_opens_a_window_is_repeated(self):
        """Nút DeskHub chỉ đòi cửa sổ có mặt, không đòi màn hình nào, nhưng cú bấm mất vẫn được bấm lại."""
        opened = 0
        for seed in range(1, 6):
            plain, _ = run_fake(seed=seed)
            trace, failure = run_fake(seed=seed, fault="lose-hub-press")
            self.assertIsNone(failure, seed)
            repeated = [line for line in trace if line.endswith(" (no effect, pressed once more)")]
            self.assertTrue(all(" main:home " in line and "DeskHub" in line for line in repeated), repeated)
            self.assertEqual([line.replace(" (no effect, pressed once more)", "") for line in trace], plain)
            opened += len(repeated)
        self.assertGreater(opened, 0)

    def test_buttons_that_always_need_two_presses_are_caught(self):
        for seed in range(1, 6):
            trace = self.assert_caught("expected ", fault="lose-first-presses", seed=seed)
            self.assertEqual(sum("pressed once more" in line for line in trace), fuzz.MAX_REPEATED_PRESSES)

    def test_english_ui_in_a_vietnamese_run_is_caught(self):
        self.assert_caught("shows English text instead of 'vi'", "vi", fault="english")

    def test_unknown_window_is_caught(self):
        self.assert_caught("unexpected window titled 'Untitled'", extra_window="Untitled")

    def test_crash_after_the_last_step_is_caught(self):
        # Khởi động và 5 bước hỏi crash 6 lần; crash chỉ hiện ở lần thứ 7, tức lần quét cuối.
        self.assert_caught("new crash report(s)", steps=5, fault="late-crash", fault_after=6)


class ScreenTableTest(unittest.TestCase):
    def test_every_expected_screen_exists(self):
        names = set(fuzz.SCREEN_BY_NAME) | {fuzz.ANY_SCREEN, fuzz.CLOSED}
        for screen in fuzz.SCREENS:
            for action in screen.actions:
                self.assertIn(action.expect, names, f"{screen.name}: {action.describe()}")

    def test_labels_accept_only_translations_outside_english(self):
        vietnamese = fuzz.Labels("vi", FAKE_CATALOG)
        self.assertEqual(vietnamese("Settings"), {"vi:Settings"})
        self.assertEqual(vietnamese(UNTRANSLATED), {UNTRANSLATED})
        self.assertEqual(fuzz.Labels("en", FAKE_CATALOG)("Settings"), {"Settings"})

    def test_real_catalog_translates_the_screen_markers(self):
        vietnamese = fuzz.Labels("vi")
        for screen in fuzz.SCREENS:
            self.assertNotIn(screen.marker[1], vietnamese(screen.marker[1]), screen.name)

    def test_candidates_use_role_aliases(self):
        window = fuzz.Window("CrossDesk", [fuzz.Element("button", "More"), fuzz.Element("button", "Incoming")])
        states = {fuzz.MAIN_WINDOW: (window, fuzz.SCREEN_BY_NAME["home"])}
        labels = fuzz.Labels("en", FAKE_CATALOG)
        plain = [action.label for _, action, _ in fuzz.candidates(states, labels)]
        aliased = [action.label for _, action, _ in fuzz.candidates(states, labels, windows.ROLE_ALIASES)]
        self.assertEqual(plain, ["More"])
        self.assertEqual(aliased, ["More", "Incoming"])

    def test_disabled_elements_are_not_candidates(self):
        window = fuzz.Window("CrossDesk", [fuzz.Element("button", "More", enabled=False)])
        states = {fuzz.MAIN_WINDOW: (window, fuzz.SCREEN_BY_NAME["home"])}
        self.assertEqual(fuzz.candidates(states, fuzz.Labels("en", FAKE_CATALOG)), [])

    def test_two_main_windows_fail(self):
        window = fuzz.Window("CrossDesk", [fuzz.Element("button", "More")])
        with self.assertRaisesRegex(fuzz.FuzzFailure, "two main windows"):
            fuzz.classify([window, window], fuzz.Labels("en", FAKE_CATALOG))

    def test_unknown_screen_lists_what_is_visible(self):
        window = fuzz.Window("CrossDesk", [fuzz.Element("button", "Mystery")])
        with self.assertRaisesRegex(fuzz.FuzzFailure, "unknown screen in the main window.*button:Mystery"):
            fuzz.classify([window], fuzz.Labels("en", FAKE_CATALOG))

    def test_profile_selects_the_language_and_stays_offline(self):
        with tempfile.TemporaryDirectory() as work:
            profile = fuzz.make_profile(Path(work) / "profile", "vi")
            text = (profile / "cache" / "config.ini").read_text(encoding="utf-8")
            self.assertIn("language = 11", text)
            self.assertIn("signal_server_host = 127.0.0.1", text)
            self.assertIn("enable_daemon = false", text)
            if os.name != "nt":
                self.assertEqual(profile.stat().st_mode & 0o777, 0o700)

    def test_fake_remote_id_is_nine_digits_from_the_seed(self):
        first = fuzz.fake_remote_id(random.Random(5))
        self.assertEqual(first, fuzz.fake_remote_id(random.Random(5)))
        self.assertRegex(first, r"^\d{9}$")


class ImageTest(unittest.TestCase):
    def capture(self, pixels, width=64, height=64, scale=0.0, alpha=1.0):
        return fuzz.Capture("w", width, height, pixels, scale, alpha)

    def test_blank_reasons(self):
        self.assertIsNone(fuzz.blank_reason(self.capture(bgra_pattern(64, 64))))
        self.assertIn("alpha is 0", fuzz.blank_reason(self.capture(bgra_pattern(64, 64), alpha=0.0)))
        self.assertIn("truncated", fuzz.blank_reason(self.capture(bgra_pattern(64, 32))))
        self.assertIn("every pixel is transparent", fuzz.blank_reason(self.capture(flat(64, 64, (9, 9, 9, 0)))))
        self.assertIn("one colour covers", fuzz.blank_reason(self.capture(flat(64, 64))))

    def test_white_window_with_a_drawn_title_bar_is_blank(self):
        # Chỉ thanh tiêu đề (40 điểm ở scale 1) có nội dung: phần thân trắng vẫn là cửa sổ trống.
        pixels = bgra_pattern(64, 40) + flat(64, 60)
        self.assertIn("one colour covers", fuzz.blank_reason(self.capture(pixels, height=100, scale=1.0)))
        self.assertIsNone(fuzz.blank_reason(self.capture(bgra_pattern(64, 100), height=100, scale=1.0)))

    def test_sparse_text_on_a_plain_background_is_not_blank(self):
        # Giống DeskHub chưa có thiết bị: nền một màu chiếm khoảng 98,5%, chữ nhiều màu khử răng cưa.
        width, height = 200, 100
        pixels = bytearray(flat(width, height, (240, 240, 240, 255)))
        for index in range(300):
            offset = (index * 37 % (width * height)) * 4
            pixels[offset:offset + 4] = bytes(((index * 8) & 0xFF, (index * 3) & 0xFF, 40, 255))
        self.assertIsNone(fuzz.blank_reason(self.capture(bytes(pixels), width, height)))

    @staticmethod
    def bmp(width, height, pixels, compression=0, masks=None, bits=32):
        """BMP theo cùng bố cục với EncodeBmp của app: header 54 byte, chiều cao âm là từ trên xuống."""
        extra = struct.pack("<III", *masks) if masks else b""
        offset = 54 + len(extra)
        header = struct.pack("<2sIHHI", b"BM", offset + len(pixels), 0, 0, offset)
        info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, bits, compression, len(pixels), 0, 0, 0, 0)
        return header + info + extra + pixels

    def test_bmp_top_down_and_bottom_up(self):
        rows = [bytes((row, row, row, 255)) * 3 for row in range(4)]
        top_down = b"".join(rows)
        self.assertEqual(fuzz.read_bmp(self.bmp(3, -4, top_down)), (3, 4, top_down))
        bottom_up = b"".join(reversed(rows))
        self.assertEqual(fuzz.read_bmp(self.bmp(3, 4, bottom_up)), (3, 4, top_down))

    def test_bmp_bitfields(self):
        pixels = bytes(range(16))
        good = self.bmp(2, -2, pixels, 3, (0xFF0000, 0xFF00, 0xFF))
        self.assertEqual(fuzz.read_bmp(good), (2, 2, pixels))
        with self.assertRaisesRegex(ValueError, "channel masks"):
            fuzz.read_bmp(self.bmp(2, -2, pixels, 3, (0xFF, 0xFF00, 0xFF0000)))

    def test_bmp_rejects_bad_input(self):
        with self.assertRaisesRegex(ValueError, "not a BMP"):
            fuzz.read_bmp(b"PNG" + bytes(60))
        with self.assertRaisesRegex(ValueError, "24 bits"):
            fuzz.read_bmp(self.bmp(2, -2, bytes(12), bits=24))
        with self.assertRaisesRegex(ValueError, "truncated"):
            fuzz.read_bmp(self.bmp(2, -2, bytes(16))[:-1])

    def test_png_keeps_pixels(self):
        pixels = bgra_pattern(5, 3)
        with tempfile.TemporaryDirectory() as out:
            path = Path(out) / "shot.png"
            fuzz.write_png(path, fuzz.Capture("w", 5, 3, pixels))
            data = path.read_bytes()
        self.assertTrue(data.startswith(b"\x89PNG\r\n\x1a\n"))
        self.assertEqual(struct.unpack(">II", data[16:24]), (5, 3))
        length = struct.unpack(">I", data[33:37])[0]
        self.assertEqual(data[37:41], b"IDAT")
        raw = zlib.decompress(data[41:41 + length])
        # Hàng đầu: byte bộ lọc 0 rồi điểm ảnh RGBA (đảo B và R của ảnh BGRA).
        self.assertEqual(raw[0], 0)
        self.assertEqual(raw[1:5], bytes((pixels[2], pixels[1], pixels[0], pixels[3])))


class LogWatchTest(unittest.TestCase):
    def test_reads_only_new_lines_and_globs(self):
        with tempfile.TemporaryDirectory() as work:
            logs = Path(work) / "logs"
            logs.mkdir()
            stderr = Path(work) / "stderr.txt"
            stderr.write_text("thread 'main' panicked at src/lib.rs\n", encoding="utf-8")
            watch = fuzz.LogWatch([stderr, logs / "*.log", Path(work) / "missing.txt"])
            self.assertEqual(watch.scan(), ["stderr.txt: thread 'main' panicked at src/lib.rs"])
            self.assertEqual(watch.scan(), [])
            (logs / "crossdesk.log").write_text("[warning] offline\n[critical] lost\n", encoding="utf-8")
            self.assertEqual(watch.scan(), ["crossdesk.log: [critical] lost"])

    def test_fatal_patterns(self):
        for line in ("[warning] signal server unreachable", "[error] Failed to connect", "[info] ready"):
            self.assertIsNone(fuzz.FATAL_PATTERNS.search(line), line)
        for line in ("src/a.cpp:3:5: runtime error: index 4 out of bounds", "libc++abi: terminating",
                     "==12==ERROR: AddressSanitizer: heap-use-after-free", "[critical] lost"):
            self.assertIsNotNone(fuzz.FATAL_PATTERNS.search(line), line)


class BackendSelectionTest(unittest.TestCase):
    def test_linux_has_no_backend(self):
        with self.assertRaisesRegex(fuzz.FuzzFailure, "no GUI backend for linux"):
            fuzz.load_backend("linux")
        self.assertIs(fuzz.load_backend("win32"), windows)

    def test_real_window_capture_is_windows_only(self):
        with tempfile.NamedTemporaryFile() as binary, mock.patch.object(fuzz.sys, "platform", "darwin"), \
                contextlib.redirect_stderr(io.StringIO()) as errors:
            with self.assertRaises(SystemExit) as raised:
                fuzz.main(["--binary", binary.name, "--real-window-capture"])
        self.assertEqual(raised.exception.code, 2)
        self.assertIn("Windows only", errors.getvalue())


class ScriptEntryTest(unittest.TestCase):
    """Chạy gui_smoke_fuzz.py theo tên tệp: module là __main__, còn backend import một bản khác của nó.

    runpy.run_path dựng lại đúng tình huống đó trong tiến trình test: mã của tệp chạy trong một
    namespace mới, không phải module gui_smoke_fuzz mà backend đã import.
    """

    def script(self):
        return runpy.run_path(str(Path(fuzz.__file__)), run_name="crossdesk_gui_smoke_script")

    def test_script_and_backends_share_the_same_types(self):
        namespace = self.script()
        for backend in (windows, macos):
            for name in ("FuzzFailure", "Element", "Window", "Capture"):
                self.assertIs(getattr(backend, name), namespace[name], f"{backend.__name__}.{name}")

    def test_script_catches_a_backend_failure_and_stops_the_app(self):
        namespace = self.script()

        class BrokenBackend:
            stopped = False

            def __init__(self, binary, profile, work, out):
                self.out = Path(out)
                self.out.mkdir(parents=True, exist_ok=True)
                self.stdout_path = self.out / "stdout.txt"
                self.stderr_path = self.out / "stderr.txt"
                for path in (self.stdout_path, self.stderr_path):
                    path.write_text("", encoding="utf-8")

            def exit_status(self):
                # Lỗi do backend thật ném ra: lớp FuzzFailure mà gui_smoke_windows đã import.
                raise windows.FuzzFailure("UI Automation helper exited")

            def stop(self):
                BrokenBackend.stopped = True
                return None

            def keep_logs(self, logs):
                pass

        module = SimpleNamespace(Backend=BrokenBackend, ROLE_ALIASES=None)
        with tempfile.TemporaryDirectory() as out, contextlib.redirect_stdout(io.StringIO()):
            trace, failure = namespace["run_language"](Path("crossdesk"), "en", 1, 1, Path(out), module)
        self.assertEqual(failure, "UI Automation helper exited")
        self.assertEqual(trace, ["language en seed 1"])
        self.assertTrue(BrokenBackend.stopped)


class StopSignalTest(unittest.TestCase):
    """Cổng quá giờ gửi SIGTERM (CTRL_BREAK trên Windows): lượt đang chạy phải dừng app và xoá hồ sơ."""

    def setUp(self):
        previous = fuzz.stop_on_signals()
        self.addCleanup(lambda: [signal.signal(number, handler) for number, handler in previous.items()])

    def test_a_stop_signal_stops_the_app_and_removes_the_profile(self):
        # Handler phải là của fuzzer; với handler mặc định, SIGTERM giết luôn tiến trình test.
        self.assertNotIn(signal.getsignal(signal.SIGTERM), (signal.SIG_DFL, signal.SIG_IGN, None))
        stopped = []
        works = []

        class HungBackend:
            def __init__(self, binary, profile, work, out):
                works.append(Path(work))
                self.out = Path(out)
                self.out.mkdir(parents=True, exist_ok=True)
                self.stdout_path = self.out / "stdout.txt"
                self.stderr_path = self.out / "stderr.txt"
                for path in (self.stdout_path, self.stderr_path):
                    path.write_text("", encoding="utf-8")

            def exit_status(self):
                signal.raise_signal(signal.SIGTERM)
                return None

            def stop(self):
                stopped.append(True)
                return None

            def keep_logs(self, logs):
                pass

        module = SimpleNamespace(Backend=HungBackend, ROLE_ALIASES=None)
        with tempfile.TemporaryDirectory() as out, tempfile.TemporaryDirectory() as work_root, \
                contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaises(fuzz.FuzzStopped):
                fuzz.run_language(Path("crossdesk"), "en", 1, 3, Path(out), module, work_root=work_root)
            # Hồ sơ nằm dưới work_root mà cổng sẽ quét, và đã bị xoá khi lượt dừng.
            self.assertEqual([work.parent for work in works], [Path(work_root).resolve()])
            self.assertEqual(os.listdir(work_root), [])
        self.assertEqual(stopped, [True])
        # Tín hiệu lặp lại trong lúc dọn dẹp bị bỏ qua.
        self.assertIs(signal.getsignal(signal.SIGTERM), signal.SIG_IGN)

    def test_a_stop_during_teardown_lets_the_teardown_finish(self):
        # Tín hiệu dừng đầu tiên tới đúng lúc đang dừng app: việc dừng app, giữ log và xoá hồ sơ phải
        # chạy hết rồi lượt mới báo là bị dừng; nếu không, app và helper còn chạy sau khi fuzzer thoát.
        steps = []
        works = []

        class FailingBackend:
            def __init__(self, binary, profile, work, out):
                works.append(Path(work))
                self.out = Path(out)
                self.out.mkdir(parents=True, exist_ok=True)
                self.stdout_path = self.out / "stdout.txt"
                self.stderr_path = self.out / "stderr.txt"
                for path in (self.stdout_path, self.stderr_path):
                    path.write_text("", encoding="utf-8")

            def exit_status(self):
                return "exit code 7"

            def stop(self):
                steps.append("stop began")
                signal.raise_signal(signal.SIGTERM)
                steps.append("app stopped")
                signal.raise_signal(signal.SIGTERM)
                steps.append("helper stopped")
                return "the app exited before the run ended (exit code 7)"

            def keep_logs(self, logs):
                steps.append("logs kept")

        module = SimpleNamespace(Backend=FailingBackend, ROLE_ALIASES=None)
        with tempfile.TemporaryDirectory() as out, tempfile.TemporaryDirectory() as work_root, \
                contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaises(fuzz.FuzzStopped) as stopped:
                fuzz.run_language(Path("crossdesk"), "en", 1, 3, Path(out), module, work_root=work_root)
            self.assertEqual(os.listdir(work_root), [], "the run profile outlived a stop during teardown")
        self.assertEqual(str(stopped.exception), "SIGTERM")
        self.assertEqual(steps, ["stop began", "app stopped", "helper stopped", "logs kept"])

    def test_a_stop_between_runs_ends_the_fuzzing_before_the_next_run(self):
        runs = []

        def finished_run(binary, language, *args, **kwargs):
            runs.append(language)
            # Tới sau khi lượt đã dọn xong (ngoài vùng interruptible): không được mất, và không có lượt sau.
            signal.raise_signal(signal.SIGTERM)
            return [f"language {language} seed 1", "step 001"], None

        backend = SimpleNamespace(preflight=lambda **options: None)
        with tempfile.NamedTemporaryFile() as binary, tempfile.TemporaryDirectory() as out, \
                mock.patch.object(fuzz, "load_backend", return_value=backend), \
                mock.patch.object(fuzz, "run_language", side_effect=finished_run), \
                contextlib.redirect_stdout(io.StringIO()) as printed:
            code = fuzz.main(["--binary", binary.name, "--out", out, "--languages", "en,vi"])
        self.assertEqual(code, 1)
        self.assertEqual(runs, ["en"])
        self.assertIn("GUI-SMOKE FAIL stopped by SIGTERM", printed.getvalue())

    def test_main_reports_a_stop_and_restores_the_signal_handlers(self):
        def outside(number, frame):
            raise AssertionError("main() did not install its stop handler")

        signal.signal(signal.SIGTERM, outside)

        def stopped_run(*args, **kwargs):
            # Như một bước fuzz đang chạy khi cổng quá giờ.
            with fuzz.interruptible():
                signal.raise_signal(signal.SIGTERM)

        backend = SimpleNamespace(preflight=lambda **options: None)
        with tempfile.NamedTemporaryFile() as binary, tempfile.TemporaryDirectory() as out, \
                mock.patch.object(fuzz, "load_backend", return_value=backend), \
                mock.patch.object(fuzz, "run_language", side_effect=stopped_run), \
                contextlib.redirect_stdout(io.StringIO()) as printed:
            code = fuzz.main(["--binary", binary.name, "--out", out])
        self.assertEqual(code, 1)
        self.assertIn("GUI-SMOKE FAIL stopped by SIGTERM", printed.getvalue())
        self.assertIn("GUI-SMOKE FAILED", printed.getvalue())
        self.assertIs(signal.getsignal(signal.SIGTERM), outside)


def process_alive(pid):
    if os.name == "nt":
        listing = subprocess.run(["tasklist", "/FI", f"PID eq {pid}", "/NH", "/FO", "CSV"], capture_output=True,
                                 text=True, stdin=subprocess.DEVNULL).stdout
        return f'"{pid}"' in listing
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    return True


def wait_dead(pid, seconds=10):
    deadline = time.time() + seconds
    while process_alive(pid) and time.time() < deadline:
        time.sleep(0.1)
    return not process_alive(pid)


class GateReaperTest(unittest.TestCase):
    """Cổng gui-smoke-fuzz quá giờ không được để lại app, helper hay hồ sơ tạm của fuzzer."""

    def run_fake(self, body, *args, timeout=3, grace=3):
        with tempfile.TemporaryDirectory() as scripts:
            script = Path(scripts) / "fake_fuzzer.py"
            script.write_text(textwrap.dedent(body), encoding="utf-8")
            work_root = Path(tempfile.mkdtemp(prefix="crossdesk-gui-smoke-work-test-")).resolve()
            command = [sys.executable, "-B", str(script), str(work_root), *map(str, args)]
            result = smoke_gates.run_reaped(command, scripts, timeout, grace, work_root)
        self.assertFalse(work_root.exists(), "the work root outlived the gate")
        return result

    def test_a_timed_out_fuzzer_is_asked_to_stop_first(self):
        with tempfile.TemporaryDirectory() as scratch:
            marker = Path(scratch) / "stopped"
            code, stdout, _, timed_out = self.run_fake("""
                import pathlib, signal, sys, time
                marker = pathlib.Path(sys.argv[2])
                def stop(number, frame):
                    marker.write_text("stopped")
                    sys.exit(3)
                for name in ("SIGTERM", "SIGBREAK"):
                    if hasattr(signal, name):
                        signal.signal(getattr(signal, name), stop)
                print("ready", flush=True)
                while True:
                    time.sleep(0.1)
                """, marker)
            self.assertTrue(timed_out)
            self.assertEqual(stdout.strip(), "ready")
            self.assertTrue(marker.is_file(), "the fuzzer never got the polite stop, so it could not stop the app")
            self.assertEqual(code, 3)

    def test_a_stuck_fuzzer_takes_its_app_down_with_it(self):
        with tempfile.TemporaryDirectory() as scratch:
            pid_file = Path(scratch) / "app.pid"
            code, _, _, timed_out = self.run_fake("""
                import os, pathlib, signal, subprocess, sys, time
                root, pid_file = sys.argv[1], pathlib.Path(sys.argv[2])
                for name in ("SIGTERM", "SIGBREAK"):
                    if hasattr(signal, name):
                        signal.signal(getattr(signal, name), signal.SIG_IGN)
                quiet = dict(stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                if os.name == "nt":
                    # Như app thật trên Windows: tiến trình con ở nhóm tiến trình riêng.
                    app = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(600)"],
                                           creationflags=subprocess.CREATE_NEW_PROCESS_GROUP, **quiet)
                else:
                    # Như app thật trên macOS: chạy từ bản sao trong thư mục làm việc, ở session riêng.
                    copy = os.path.join(root, "run", "FakeApp")
                    os.makedirs(os.path.dirname(copy))
                    os.symlink("/bin/sleep", copy)
                    app = subprocess.Popen([copy, "600"], start_new_session=True, **quiet)
                pid_file.write_text(str(app.pid))
                while True:
                    time.sleep(0.1)
                """, pid_file)
            self.assertTrue(timed_out)
            self.assertNotEqual(code, 0)
            app = int(pid_file.read_text())
            self.addCleanup(lambda: process_alive(app) and os.kill(app, signal.SIGKILL if os.name != "nt" else 9))
            self.assertTrue(wait_dead(app), "the app outlived the timed-out gate")

    LEAKY_FUZZER = """
        import os, pathlib, signal, subprocess, sys, tempfile, time
        root, pid_file, mode = sys.argv[1], pathlib.Path(sys.argv[2]), sys.argv[3]
        # Thư mục hiện hành nằm ngoài thư mục tạm của test: app bị bỏ lại thì test báo FAIL rõ ràng
        # thay vì lỗi xoá thư mục đang bị giữ trên Windows.
        quiet = dict(stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                     cwd=tempfile.gettempdir())
        if os.name == "nt":
            # Như app thật trên Windows: tiến trình con ở nhóm tiến trình riêng.
            app = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(600)"],
                                   creationflags=subprocess.CREATE_NEW_PROCESS_GROUP, **quiet)
        else:
            # Như app thật trên macOS: chạy từ bản sao trong thư mục làm việc, ở session riêng.
            copy = os.path.join(root, "run", "FakeApp")
            os.makedirs(os.path.dirname(copy))
            os.symlink("/bin/sleep", copy)
            app = subprocess.Popen([copy, "600"], start_new_session=True, **quiet)
        pid_file.write_text(str(app.pid))
        if mode == "exit":
            sys.exit(0)
        # Như fuzzer bị cắt ngang lúc đang dọn dẹp: nhận lời xin dừng rồi thoát ngay, bỏ app lại.
        for name in ("SIGTERM", "SIGBREAK"):
            if hasattr(signal, name):
                signal.signal(getattr(signal, name), lambda number, frame: sys.exit(3))
        print("ready", flush=True)
        while True:
            time.sleep(0.1)
        """

    def assert_app_reaped(self, pid_file):
        app = int(pid_file.read_text())
        self.addCleanup(lambda: process_alive(app) and os.kill(app, signal.SIGKILL if os.name != "nt" else 9))
        self.assertTrue(wait_dead(app), "the app the fuzzer left behind outlived the gate")

    def test_an_app_left_by_a_fuzzer_that_exits_is_reaped(self):
        with tempfile.TemporaryDirectory() as scratch:
            pid_file = Path(scratch) / "app.pid"
            code, _, _, timed_out = self.run_fake(self.LEAKY_FUZZER, pid_file, "exit")
            self.assertEqual((code, timed_out), (0, False))
            self.assertTrue(pid_file.is_file(), "the fake fuzzer did not start its app")
            self.assert_app_reaped(pid_file)

    def test_an_app_left_by_a_fuzzer_that_stops_within_the_grace_is_reaped(self):
        with tempfile.TemporaryDirectory() as scratch:
            pid_file = Path(scratch) / "app.pid"
            code, stdout, _, timed_out = self.run_fake(self.LEAKY_FUZZER, pid_file, "stop", timeout=3, grace=20)
            self.assertTrue(timed_out)
            self.assertEqual((code, stdout.strip()), (3, "ready"))
            self.assert_app_reaped(pid_file)

    def test_the_gate_runs_the_fuzzer_under_the_work_root_it_sweeps(self):
        context = SimpleNamespace(gui_binary=Path("crossdesk"), root=Path(smoke_gates.__file__).parents[2],
                                  note=lambda line: None)
        with mock.patch.object(smoke_gates, "run_reaped", return_value=(None, "", "", True)) as reaped, \
                mock.patch.object(smoke_gates.sys, "platform", "darwin"):
            problems = smoke_gates.gate_gui_smoke_fuzz(context)
        command, _, timeout, grace, work_root = reaped.call_args.args
        self.addCleanup(shutil.rmtree, work_root, True)
        self.addCleanup(shutil.rmtree, problems[0].rsplit("traces in ", 1)[1], True)
        self.assertEqual(command[command.index("--work-root") + 1], str(work_root))
        self.assertEqual((timeout, grace), (smoke_gates.GUI_SMOKE_TIMEOUT, smoke_gates.GUI_SMOKE_STOP_GRACE))
        self.assertIn("the app and its helpers were stopped", problems[0])

    def test_a_finished_run_is_not_reported_as_a_timeout(self):
        code, stdout, _, timed_out = self.run_fake("print('GUI-SMOKE OK')\n")
        self.assertEqual((code, stdout.strip(), timed_out), (0, "GUI-SMOKE OK", False))


@unittest.skipUnless(sys.platform == "darwin", "CoreFoundation is macOS only")
class MacAccessibilityMemoryTest(unittest.TestCase):
    """Giá trị copy từ AXUIElementCopyAttributeValue phải được trả lại, nếu không bộ nhớ tăng theo mỗi bước."""

    def setUp(self):
        self.api = macos.api()
        cf = ctypes.CDLL(ctypes.util.find_library("CoreFoundation"))
        callbacks = ctypes.addressof(ctypes.c_char.in_dll(cf, "kCFTypeArrayCallBacks"))
        create = macos._bind(cf, "CFArrayCreateMutable", ctypes.c_void_p,
                             [ctypes.c_void_p, ctypes.c_long, ctypes.c_void_p])
        self.new_array = lambda: create(None, 0, callbacks)
        self.append = macos._bind(cf, "CFArrayAppendValue", None, [ctypes.c_void_p, ctypes.c_void_p])
        self.count = macos._bind(cf, "CFGetRetainCount", ctypes.c_long, [ctypes.c_void_p])
        self.new_data = macos._bind(cf, "CFDataCreateMutable", ctypes.c_void_p, [ctypes.c_void_p, ctypes.c_long])

    def copied(self, value):
        """AXUIElementCopyAttributeValue giả: trao người gọi một tham chiếu +1 tới value."""
        def copy(element, key, out):
            out._obj.value = self.api.CFRetain(value)
            return 0
        return mock.patch.object(self.api, "AXUIElementCopyAttributeValue", copy)

    def test_children_array_is_released_and_children_live_as_long_as_the_snapshot(self):
        child, children = self.new_array(), self.new_array()
        self.append(children, child)
        self.addCleanup(self.api.CFRelease, child)
        self.addCleanup(self.api.CFRelease, children)
        # Một tham chiếu cố ý không trả: bản thiếu CFRetain sẽ nhả thừa một lần, test báo lỗi chứ không crash.
        self.api.CFRetain(child)
        array_before, child_before = self.count(children), self.count(child)
        with self.copied(children):
            error, items = self.api.attribute(None, "AXChildren")
        self.assertEqual(error, 0)
        self.assertEqual(self.count(children), array_before, "the copied AXChildren array leaked")
        self.assertEqual(self.count(child), child_before + 1, "a child must stay valid while the snapshot lives")
        self.assertEqual(self.api.CFArrayGetCount(items[0]), 0)
        del items
        gc.collect()
        self.assertEqual(self.count(child), child_before, "a child outlived its snapshot")

    def test_copied_strings_and_elements_are_released(self):
        text = self.api.CFStringCreateWithCString(None, "Remote ID, long enough not to be tagged".encode(),
                                                  macos.UTF8)
        self.addCleanup(self.api.CFRelease, text)
        before = self.count(text)
        with self.copied(text):
            _, value = self.api.attribute(None, "AXTitle")
        self.assertEqual(value, "Remote ID, long enough not to be tagged")
        self.assertEqual(self.count(text), before, "the copied AXTitle string leaked")
        element = self.new_data(None, 0)  # đứng thay một AXUIElement: kiểu CF không đổi được sang Python
        self.addCleanup(self.api.CFRelease, element)
        before = self.count(element)
        with self.copied(element):
            _, handle = self.api.attribute(None, "AXFocusedApplication")
        self.assertEqual(self.count(element), before + 1)
        del handle
        gc.collect()
        self.assertEqual(self.count(element), before, "the copied element leaked")


@unittest.skipIf(os.name == "nt", "screencapture and flock are not on Windows")
class MacCaptureTest(unittest.TestCase):
    """screencapture giả hỏng đúng như bản thật: một lệnh khác đang chụp thì không tạo được ảnh."""

    # Thư mục busy là "đang có người chụp"; tệp failures chứa số lần còn phải hỏng trước khi chụp được.
    FAKE = """\
        #!/bin/sh
        for last; do :; done
        refuse() { echo "could not create image from window" >&2; exit 1; }
        echo shot >> "$FAKE_ROOT/calls"
        left=$(cat "$FAKE_ROOT/failures" 2>/dev/null || echo 0)
        if [ "$left" -gt 0 ]; then echo $((left - 1)) > "$FAKE_ROOT/failures"; refuse; fi
        mkdir "$FAKE_ROOT/busy" 2>/dev/null || refuse
        sleep 0.05
        cp "$FAKE_ROOT/image.bmp" "$last"
        rmdir "$FAKE_ROOT/busy"
        """

    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="crossdesk-capture-test-"))
        self.addCleanup(shutil.rmtree, self.root, True)
        tool = self.root / "screencapture"
        tool.write_text(textwrap.dedent(self.FAKE))
        tool.chmod(0o755)
        self.pixels = bgra_pattern(2, 2)
        (self.root / "image.bmp").write_bytes(ImageTest.bmp(2, -2, self.pixels))
        environment = {"PATH": f"{self.root}{os.pathsep}{os.environ['PATH']}", "FAKE_ROOT": str(self.root)}
        for patch in (mock.patch.dict(os.environ, environment),
                      mock.patch.object(macos, "CAPTURE_LOCK", self.root / "lock"),
                      mock.patch.object(macos, "CAPTURE_RETRY_SECONDS", 0)):
            patch.start()
            self.addCleanup(patch.stop)

    def backend(self, name):
        backend = macos.Backend.__new__(macos.Backend)
        backend.capture_path = self.root / f"{name}.bmp"
        backend._window_records = lambda: [(7, name, 2, 1.0)]
        return backend

    def test_runs_that_share_a_machine_take_turns(self):
        with mock.patch.object(macos, "CAPTURE_ATTEMPTS", 1), ThreadPoolExecutor(6) as pool:
            runs = [pool.submit(self.backend(f"run {index}").captures) for index in range(12)]
            images = [run.result()[0] for run in runs]
        self.assertEqual({bytes(image.pixels) for image in images}, {bytes(self.pixels)})

    def test_a_planted_lock_is_neither_followed_nor_truncated(self):
        precious = self.root / "precious"
        for plant in (os.symlink, os.link):
            with self.subTest(plant=plant.__name__):
                precious.write_text("keep me")
                macos.CAPTURE_LOCK.unlink(missing_ok=True)
                plant(precious, macos.CAPTURE_LOCK)
                with self.assertRaisesRegex(fuzz.FuzzFailure, "capture lock"):
                    self.backend("planted").captures()
                self.assertEqual(precious.read_text(), "keep me")
                self.assertFalse((self.root / "calls").exists())

    def test_a_dangling_link_does_not_create_a_file(self):
        os.symlink(self.root / "elsewhere", macos.CAPTURE_LOCK)
        with self.assertRaisesRegex(fuzz.FuzzFailure, "capture lock"):
            self.backend("planted").captures()
        self.assertFalse((self.root / "elsewhere").exists())

    def test_a_capture_of_another_program_only_delays_the_image(self):
        (self.root / "failures").write_text("3")
        self.assertEqual(len(self.backend("late").captures()), 1)
        self.assertEqual(len((self.root / "calls").read_text().split()), 4)

    def test_a_window_that_never_gives_an_image_still_fails_the_run(self):
        (self.root / "failures").write_text("99")
        with self.assertRaisesRegex(fuzz.FuzzFailure, "could not create image from window"):
            self.backend("dead").captures()
        self.assertEqual(len((self.root / "calls").read_text().split()), macos.CAPTURE_ATTEMPTS)


class WindowsBackendTest(unittest.TestCase):
    def test_roles(self):
        self.assertEqual(windows.abstract_role("Button", "Invoke,Toggle"), "switch")
        self.assertEqual(windows.abstract_role("Button", "Invoke"), "button")
        self.assertEqual(windows.abstract_role("CheckBox", "Toggle"), "switch")
        self.assertIsNone(windows.abstract_role("Pane", ""))

    def test_elements_from_reply(self):
        reply = {"elements": [
            {"id": 1, "type": "Button", "name": "More", "patterns": "Invoke"},
            {"id": 2, "type": "Button", "name": "Hidden", "patterns": "Invoke", "offscreen": True},
            {"id": 3, "type": "Pane", "name": "Body"},
            {"id": 4, "type": "Edit", "name": None, "enabled": False},
        ]}
        elements = windows.elements_from_reply(42, reply)
        self.assertEqual([(item.role, item.name, item.enabled, item.handle) for item in elements],
                         [("button", "More", True, ("uia", "42 1")), ("field", "", False, ("uia", "42 4"))])

    def test_exit_label(self):
        self.assertEqual(windows.exit_label(0xC0000005), "exception 0xC0000005")
        self.assertEqual(windows.exit_label(-1073741819), "exception 0xC0000005")
        self.assertEqual(windows.exit_label(1), "exit code 1")

    def test_frame_titles(self):
        self.assertEqual(windows.frame_titles(["CrossDesk", "CrossDesk DeskHub"]),
                         {"main": "CrossDesk", "hub": "CrossDesk DeskHub"})
        self.assertEqual(windows.frame_titles(["CrossDesk"])["hub"], "CrossDesk hub")

    def test_crash_report_must_name_this_binary(self):
        report = "Version=1\nAppPath=C:\\build\\X\\crossdesk.exe\nAppName=crossdesk.exe\n"
        self.assertTrue(windows.report_matches(report, "C:/build/x/crossdesk.exe"))
        self.assertFalse(windows.report_matches(report, "C:/other/crossdesk.exe"))
        self.assertFalse(windows.report_matches("AppName=C:\\build\\X\\crossdesk.exe\n", "C:/build/x/crossdesk.exe"))

    def preflight(self, os_name="nt", powershell="powershell.exe", session=1, **options):
        fake_api = SimpleNamespace(session_id=mock.Mock(return_value=session))
        with mock.patch.object(windows.os, "name", os_name), \
                mock.patch.object(windows.shutil, "which", return_value=powershell), \
                mock.patch.object(windows, "api", return_value=fake_api):
            windows.preflight(**options)
        return fake_api.session_id

    def test_preflight(self):
        with self.assertRaisesRegex(fuzz.FuzzFailure, "needs Windows"):
            self.preflight(os_name="posix")
        with self.assertRaisesRegex(fuzz.FuzzFailure, "powershell"):
            self.preflight(powershell=None)
        # Mặc định (ảnh dựng) chạy được trong session 0, nơi cổng kiểm chạy qua ssh.
        self.assertFalse(self.preflight(session=0).called)
        self.preflight(session=2, real_window_capture=True)

    def test_real_window_capture_refuses_session_0(self):
        with self.assertRaisesRegex(fuzz.FuzzFailure, "refuses to run in session 0"):
            self.preflight(session=0, real_window_capture=True)


if __name__ == "__main__":
    unittest.main()
