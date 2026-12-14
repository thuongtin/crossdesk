#!/usr/bin/env python3
"""Test cho chốt an toàn của `input_gates.py`: test phím nào có thể gửi phím thật thì không được chạy.

Máy chạy kiểm tra là máy đang có người dùng. Chốt này chỉ được thử trên mã nguồn giả: một đột biến trong
prove_regressions.py mà cổng không bắt được sẽ gõ thật vào cửa sổ của người đó.
"""

import tempfile
import unittest
from pathlib import Path
from unittest import mock

import regression_gates  # noqa: F401  (đăng ký các cổng trước khi nhập input_gates)
import input_gates
import typing_gates

SAFE = '''// CGEventPost(kCGHIDEventTap, event) chỉ được nhắc trong chú thích này.
#define CGEventPost recorder::Post
#include "keyboard_capturer.cpp"
int main() { host.SendKeyboardCommand(0x41, true); }
'''


class LiveInputTest(unittest.TestCase):
    def check(self, source, mocked=("CGEventPost",)):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            tests = root / input_gates.KEY_TEST_DIR
            tests.mkdir(parents=True)
            (tests / "sample_test.cpp").write_text(source, encoding="utf-8")
            entry = (("sample_test.cpp", "passed", mocked),)
            with mock.patch.object(input_gates.gates, "compile_cxx", return_value="not built") as compile_cxx:
                problems = input_gates.run_key_tests(root, entry, [], [])
            return problems, compile_cxx.called

    def test_recorded_events_may_run(self):
        self.assertTrue(self.check(SAFE)[1])

    def assert_refused(self, source, text, mocked=("CGEventPost",)):
        problems, built = self.check(source, mocked)
        self.assertIn(text, " ".join(problems))
        self.assertFalse(built, "a test that can type on the live desktop must not even be built")

    def test_missing_replacement_is_refused(self):
        self.assert_refused(SAFE.replace("#define CGEventPost recorder::Post\n", ""), "CGEventPost must be replaced")

    def test_commented_out_replacement_is_refused(self):
        self.assert_refused(SAFE.replace("#define CGEventPost", "// #define CGEventPost"), "CGEventPost must be replaced")

    def test_injection_without_a_declared_replacement_is_refused(self):
        self.assert_refused(SAFE, "injects keys", mocked=())

    def test_direct_calls_are_refused(self):
        for call in ("CGEventPostToPid(pid, event)", "SendInput(1, &input, sizeof(input))", "keybd_event(0x41, 0, 0, 0)",
                     "TISSelectInputSource(source)", "ActivateKeyboardLayout(layout, 0)", "LoadKeyboardLayoutW(id, 1)"):
            with self.subTest(call=call):
                self.assert_refused(SAFE.replace("int main() {", "int main() { " + call + ";"), "must not call")

    def test_every_real_key_test_is_safe(self):
        root = Path(__file__).resolve().parents[2]
        tests = input_gates.MACOS_KEY_TESTS + input_gates.WINDOWS_KEY_TESTS + typing_gates.MACOS_TYPING_TESTS
        self.assertEqual(input_gates.live_input_problems(root, tests), [])


if __name__ == "__main__":
    unittest.main()
