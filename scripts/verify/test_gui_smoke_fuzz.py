"""Test của fuzzer GUI (gui_smoke_fuzz.py) với một app giả, không cần build CrossDesk hay màn hình.

App giả là một máy trạng thái dựng từ chính bảng SCREENS: mỗi màn hình hiện dấu nhận dạng và các
nút của nó, bấm nút thì sang màn hình mà bảng mong đợi. Từng lỗi (app thoát, dòng chết trong log,
báo cáo crash, giành focus, cửa sổ trống, bấm không ăn, bản tiếng Việt hiện tiếng Anh) được bật
sau một số lần bấm để chứng minh lượt fuzz bắt được nó.
"""

import contextlib
import io
import os
import random
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import gui_smoke_fuzz as fuzz  # noqa: E402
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
