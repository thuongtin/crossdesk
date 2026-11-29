"""Kiểm thử build_path_leaks.py: so home theo hai kiểu dấu gạch, UTF-16LE, tên tài khoản theo từ.

Chạy: python3 -B -m unittest discover -s scripts/release -p test_build_path_leaks.py
"""

import contextlib
import importlib.util
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock


SCRIPT = Path(__file__).resolve().with_name("build_path_leaks.py")
spec = importlib.util.spec_from_file_location("build_path_leaks", SCRIPT)
leaks = importlib.util.module_from_spec(spec)
spec.loader.exec_module(leaks)

# Danh tính giả; không phải tài khoản build thật.
WINDOWS = ("C:\\Users\\Quokka", "Quokka")
MAC = ("/Users/quokka", "quokka")
HOME = leaks.HOME_CATEGORY
ACCOUNT = leaks.ACCOUNT_CATEGORY
WORD = leaks.WORD_CATEGORY


def counts(data, *identities):
    patterns, _ = leaks.build_patterns(list(identities))
    return dict(leaks.scan_bytes(data, patterns))


class PatternTest(unittest.TestCase):
    def test_windows_home_matches_both_slash_styles_and_any_case(self):
        data = b"c:/users/QUOKKA/AppData/x.c\0C:\\Users\\Quokka\\.cargo\\y.rs"
        self.assertEqual(counts(data, WINDOWS), {HOME: 2, ACCOUNT: 2})

    def test_wide_strings_are_found(self):
        data = "C:\\Users\\Quokka\\AppData\\Local\\.xmake".encode("utf-16-le")
        self.assertEqual(counts(data, WINDOWS), {HOME: 1, ACCOUNT: 1})

    def test_account_inside_another_word_is_ignored(self):
        self.assertEqual(counts(b"quokkas squokka QuokkaBot", MAC), {})
        self.assertEqual(counts("quokkas".encode("utf-16-le"), MAC), {})

    def test_account_outside_a_path_is_only_a_warning(self):
        # Tên tài khoản trùng một từ thường trong giao diện không phải rò rỉ đường dẫn.
        mark = ("/Users/mark", "mark")
        self.assertEqual(counts(b"Mark all as read\0built by quokka.", mark, MAC), {WORD: 2})
        self.assertEqual(counts("Mark all as read".encode("utf-16-le"), mark), {WORD: 1})

    def test_account_as_a_path_component_is_a_leak(self):
        # Đường dẫn ngoài home vẫn bị bắt, và không bị đếm thêm thành cảnh báo.
        self.assertEqual(counts(b"D:\\cache\\Quokka\\a.c /srv/build/quokka/b.c", MAC), {ACCOUNT: 2})
        self.assertEqual(counts("E:\\quokka\\x".encode("utf-16-le"), MAC), {ACCOUNT: 1})
        self.assertEqual(counts(b"/Users/mark/.xmake/cache/a.c Mark", ("/Users/mark", "mark")),
                         {HOME: 1, ACCOUNT: 1, WORD: 1})
        # Đường dẫn tương đối bắt đầu bằng tên tài khoản cũng là rò rỉ.
        self.assertEqual(counts(b"quokka/project/a.c\0./Quokka\\b.c", MAC), {ACCOUNT: 2})
        self.assertEqual(counts("quokka\\x".encode("utf-16-le"), MAC), {ACCOUNT: 1})
        self.assertEqual(counts(b"squokka/a.c quokka-bot/b.c", MAC), {WORD: 1})

    def test_trailing_slash_in_identity_is_ignored(self):
        self.assertEqual(counts(b"/Users/quokka/build", ("/Users/quokka/", "quokka")), {HOME: 1, ACCOUNT: 1})

    def test_generic_account_is_checked_by_home_only(self):
        patterns, notes = leaks.build_patterns([("/home/builder", "builder")])
        self.assertEqual(notes, ["1 generic account name(s) checked by home path only"])
        self.assertEqual(dict(leaks.scan_bytes(b"/home/builder/src/a.c builder", patterns)), {HOME: 1})

    def test_root_identity_ignores_system_constants(self):
        # Hằng hợp lệ của GLib, D-Bus và libupnp chứa "/root"; home của root không mang tên ai.
        for home in ("/root", "/root/", "/var/root"):
            patterns, notes = leaks.build_patterns([(home, "root")])
            self.assertEqual(len(notes), 2)
            self.assertIn("1 root identity(ies) not checked", notes[0])
            self.assertIn("nothing to look for", notes[1])
            data = b'/dev/root\0/org/a11y/atspi/accessible/root\0"/root/device" element not found\0/var/root'
            self.assertEqual(dict(leaks.scan_bytes(data, patterns)), {})
        # Danh tính khác đi cùng root vẫn được so đầy đủ.
        self.assertEqual(counts(b"/dev/root /Users/quokka/.xmake/cache/a.c", ("/root", "root"), MAC),
                         {HOME: 1, ACCOUNT: 1})
        # Home hệ thống mà tên tài khoản không chung chung: tên vẫn được so.
        patterns, notes = leaks.build_patterns([("/root", "quokka")])
        self.assertEqual(notes, ["1 system home path(s) not checked; their account names still are"])
        self.assertEqual(dict(leaks.scan_bytes(b"/dev/root /srv/quokka/a.c", patterns)), {ACCOUNT: 1})

    def test_product_account_ignores_the_release_url_but_not_build_paths(self):
        # Tài khoản trùng tên sản phẩm: URL cập nhật bắt buộc không phải rò rỉ, đường dẫn build thì có.
        identity = ("/Users/crossdesk", "crossdesk")
        patterns, notes = leaks.build_patterns([identity])
        self.assertEqual(notes, ["1 account name(s) shared with the product checked as a home folder only"])
        release_url = b"https://github.com/thuongtin/crossdesk/releases CrossDesk crossdesk_service.exe"
        self.assertEqual(dict(leaks.scan_bytes(release_url, patterns)), {})
        self.assertEqual(counts(b"/Users/crossdesk/.xmake/cache/a.c", identity), {HOME: 1, ACCOUNT: 1})
        # Cùng tên làm thư mục home ở máy khác (Linux, Windows) vẫn bị bắt.
        self.assertEqual(counts(b"/home/CrossDesk/src/b.c", identity), {ACCOUNT: 1})
        self.assertEqual(counts("D:\\home\\crossdesk\\x".encode("utf-16-le"), identity), {ACCOUNT: 1})
        self.assertEqual(counts(b"/home/crossdesks/c", identity), {})

    def test_clean_data_has_no_hits(self):
        self.assertEqual(counts(b"~/.xmake/packages/r/rust/lib.rlib /usr/lib/ssl", MAC, WINDOWS), {})


class IdentityTest(unittest.TestCase):
    def test_reads_home_and_account(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "windows.txt"
            path.write_text("\ufeffhome=C:\\Users\\Quokka\r\naccount=Quokka\r\n", encoding="utf-8")
            self.assertEqual(leaks.read_identity(path), WINDOWS)

    def test_rejects_incomplete_file(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "linux.txt"
            path.write_text("home=/home/quokka\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                leaks.read_identity(path)


class MainTest(unittest.TestCase):
    def run_main(self, root, *args):
        output = io.StringIO()
        argv = ["build_path_leaks.py", *args, str(root)]
        with mock.patch.object(sys, "argv", argv), mock.patch.object(leaks, "local_identity", return_value=MAC), \
                contextlib.redirect_stdout(output):
            return leaks.main(), output.getvalue()

    def test_reports_counts_without_the_identity(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory) / "gate"
            (root / "sub").mkdir(parents=True)
            (root / "sub" / "a.dll").write_bytes("C:\\Users\\Quokka\\src".encode("utf-16-le"))
            (root / "clean.exe").write_bytes(b"nothing here")
            identity = Path(directory) / "windows.txt"
            identity.write_text("home=C:\\Users\\Quokka\naccount=Quokka\n", encoding="utf-8")
            status, output = self.run_main(root, "--identity", str(identity))
        self.assertEqual(status, 1)
        self.assertIn("gate/sub/a.dll: build account name x1, build home path x1", output)
        self.assertIn("1 of 2 files", output)
        self.assertNotIn("quokka", output.lower())

    def test_warnings_do_not_fail(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory) / "app"
            root.mkdir()
            (root / "ui.bin").write_bytes(b"Quokka mode")
            status, output = self.run_main(root)
        self.assertEqual(status, 0)
        self.assertIn("WARNING (not a path; review): app/ui.bin: build account name outside a path x1", output)
        self.assertIn("passed: 1 files", output)

    def test_passes_clean_tree(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory) / "app"
            root.mkdir()
            (root / "bin").write_bytes(b"~/src/main.cpp")
            status, output = self.run_main(root)
        self.assertEqual(status, 0)
        self.assertIn("passed: 1 files", output)

    def test_missing_input_is_an_error(self):
        with tempfile.TemporaryDirectory() as directory:
            with contextlib.redirect_stderr(io.StringIO()):
                status, _ = self.run_main(Path(directory) / "missing")
        self.assertEqual(status, 2)


if __name__ == "__main__":
    unittest.main()
