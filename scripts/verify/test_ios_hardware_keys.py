"""Bàn phím phần cứng của iOS gửi phím vật lý tới host Windows chỉ khi host gõ ra đúng ký tự người dùng vừa gõ.

Upstream v1.7.13 chuyển mọi phím của bàn phím phần cứng tới host Windows thành phím vật lý trước khi UIKit áp bố cục
của máy, nên `ö` trên bàn phím Đức tới host bố cục US thành `;` (PR 61, Devin). Test biên dịch đúng
`RemotePhysicalKeyboard.swift` của app cho Mac Catalyst rồi chạy bảng kịch bản, và đọc chỗ gọi trong
`RemoteSystemKeyboard.swift`. Host chỉ nhận phím (không báo `supportsTextInput`) thì mọi phím vẫn đi thẳng như upstream:
đường chữ của host đó bỏ chữ ngoài ASCII, gõ lại chữ ASCII bằng phím bố cục US và nhả Shift đang giữ (PR 61, Devin lần
hai, ba và bốn). Fork không phát hành bản iOS, nên đây là kiểm tra trên mã nguồn, không phải trên app.
"""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
INPUT = ROOT / "apps/ios/CrossDeskMobile/Input"
PHYSICAL = INPUT / "RemotePhysicalKeyboard.swift"
SYSTEM = INPUT / "RemoteSystemKeyboard.swift"

# (vị trí phím HID, ký tự UIKit gõ ra, phím bổ trợ, host nhận chữ không, có chuyển phím vật lý không, mô tả)
TEXT_HOST_CASES = (
    (0x04, "a", "", True, "US a"),
    (0x04, "A", "shift", True, "US Shift+A"),
    (0x04, "A", "", True, "US A with Caps Lock"),
    (0x1F, "@", "shift", True, "US Shift+2"),
    (0x33, ";", "", True, "US semicolon"),
    (0x34, '"', "shift", True, "US Shift+quote"),
    (0x64, "\\", "", True, "backslash of the 102nd key"),
    (0x2C, " ", "", True, "space"),
    (0x33, "ö", "", False, "German o umlaut"),
    (0x1C, "z", "", False, "German Z on the Y key"),
    (0x1D, "Y", "shift", False, "German Shift+Y on the Z key"),
    (0x1F, '"', "shift", False, "German Shift+2"),
    (0x1E, "&", "", False, "French 1 key without Shift"),
    (0x1E, "1", "shift", False, "French Shift+1"),
    (0x2E, "", "", False, "dead key"),
    (0x64, "<", "", False, "German 102nd key"),
    (0x28, "\r", "", True, "Return"),
    (0x2A, "\b", "", True, "Backspace"),
    (0x3A, "", "", True, "F1"),
    (0x50, "", "", True, "Left arrow"),
    (0xE1, "", "shift", True, "Shift itself"),
    (0x04, "å", "alternate", True, "Option+A stays a shortcut"),
    (0x33, "ö", "command", True, "Command+o umlaut stays a shortcut"),
    (0x06, "c", "control", True, "Control+C"),
    (0x1F, "é", "", False, "French e acute"),
)
KEY_ONLY_HOST_CASES = (
    (0x04, "a", "", True, "US a to a key-only host"),
    (0x33, "ö", "", True, "German o umlaut to a key-only host"),
    (0x1F, "é", "", True, "French e acute to a key-only host"),
    (0x2E, "", "", True, "dead key to a key-only host"),
    # Đường ASCII gõ lại bằng phím bố cục US: host AZERTY gõ `7` thay cho `&`, và Shift đang giữ bị nhả.
    (0x1C, "z", "", True, "German Z to a key-only host stays a key"),
    (0x1F, '"', "shift", True, "German Shift+2 to a key-only host stays a key"),
    (0x1E, "&", "", True, "French 1 key to a key-only host stays a key"),
    (0x64, "<", "", True, "German 102nd key to a key-only host stays a key"),
)
CASES = tuple((usage, characters, modifier, True, forwarded, name)
              for usage, characters, modifier, forwarded, name in TEXT_HOST_CASES) + tuple(
    (usage, characters, modifier, False, forwarded, name)
    for usage, characters, modifier, forwarded, name in KEY_ONLY_HOST_CASES)

HARNESS = r'''
import UIKit

@main
enum HardwareKeyTests {
    static func main() {
        let names: [String: UIKeyModifierFlags] = ["": [], "shift": .shift, "alternate": .alternate,
                                                   "command": .command, "control": .control]
        var failed = 0
        for line in CommandLine.arguments.dropFirst() {
            let parts = line.split(separator: "\t", omittingEmptySubsequences: false).map(String.init)
            let usage = Int(parts[0], radix: 16)!
            let characters = String(String.UnicodeScalarView(parts[1].split(separator: ",").compactMap {
                UInt32($0, radix: 16).flatMap(UnicodeScalar.init) }))
            let forwarded = !RemotePhysicalKeyboard.sendsAsText(
                usage: usage, characters: characters, modifiers: names[parts[2]]!, hostAcceptsText: parts[3] == "1")
            if forwarded != (parts[4] == "1") {
                print("FAIL \(parts[5]): forwarded=\(forwarded)")
                failed += 1
            }
        }
        print(failed == 0 ? "hardware keys: PASS" : "hardware keys: \(failed) failed")
    }
}
'''


def case_argument(usage, characters, modifier, host_accepts_text, forwarded, name):
    scalars = ",".join(f"{ord(char):x}" for char in characters)
    return f"{usage:x}\t{scalars}\t{modifier}\t{int(host_accepts_text)}\t{int(forwarded)}\t{name}"


class CallSiteTest(unittest.TestCase):
    def test_the_system_keyboard_asks_before_forwarding_a_printable_key(self):
        text = SYSTEM.read_text(encoding="utf-8")
        start = text.find("private func unhandledPresses(")
        body = text[start:text.find("\n    }\n", start)] if start >= 0 else ""
        pattern = (r"if !shortcut && !mapped, let key = keys\[usage\],\s*"
                   r"RemotePhysicalKeyboard\.sendsAsText\(usage: Int\(usage\.rawValue\), "
                   r"characters: key\.characters,\s*modifiers: key\.modifierFlags, "
                   r"hostAcceptsText: hostAcceptsText\) \{\s*return false\s*\}")
        self.assertEqual(len(re.findall(pattern, body)), 1, "RemoteSystemKeyboard.unhandledPresses must leave a key "
                         "whose character the host would type differently to UIKit")
        self.assertLess(body.find("sendsAsText"), body.find("prepareShortcut()"))

    def test_the_host_text_capability_reaches_the_editor(self):
        # Thiếu một mắt nối thì hostAcceptsText giữ false và mọi phím lại đi thẳng như upstream, kể cả `ö`.
        text = SYSTEM.read_text(encoding="utf-8")
        for wiring in ("hostAcceptsText: session.supportsTextInput,", "    let hostAcceptsText: Bool\n",
                       "controller.editor.hostAcceptsText = hostAcceptsText\n"):
            self.assertEqual(text.count(wiring), 1, wiring)


@unittest.skipUnless(sys.platform == "darwin" and shutil.which("xcrun"), "needs the Apple Swift toolchain")
class HardwareKeyTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="crossdesk-ios-keys-")
        cls.addClassCleanup(cls.temp.cleanup)
        work = Path(cls.temp.name)
        harness = work / "main.swift"
        harness.write_text(HARNESS, encoding="utf-8")
        sdk = subprocess.run(["xcrun", "--sdk", "macosx", "--show-sdk-path"], check=True, capture_output=True,
                             text=True).stdout.strip()
        cls.binary = work / "hardware_keys"
        build = subprocess.run(
            ["xcrun", "swiftc", "-parse-as-library", "-target", "arm64-apple-ios17.0-macabi", "-sdk", sdk,
             "-Fsystem", f"{sdk}/System/iOSSupport/System/Library/Frameworks",
             "-I", f"{sdk}/System/iOSSupport/usr/include", str(PHYSICAL), str(harness), "-o", str(cls.binary)],
            capture_output=True, text=True)
        if build.returncode != 0:
            raise AssertionError(f"swiftc failed:\n{build.stderr[-2000:]}")

    def test_only_keys_the_host_types_the_same_are_forwarded(self):
        result = subprocess.run([str(self.binary)] + [case_argument(*case) for case in CASES],
                                capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stderr[-2000:])
        self.assertIn("hardware keys: PASS", result.stdout, result.stdout)


if __name__ == "__main__":
    unittest.main()
