"""Kiểm thử phần kiểm Scripts của gói macOS trong check_conformance.py.

Chạy: python3 -B -m unittest discover -s scripts/release -p test_check_conformance.py
"""

import importlib.util
from pathlib import Path
import shutil
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().with_name("check_conformance.py")
spec = importlib.util.spec_from_file_location("check_conformance", SCRIPT)
gate = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gate)

MACOS_SCRIPTS = Path(__file__).resolve().parents[2] / "apps" / "desktop" / "scripts" / "macos"
# Tên trong phần Scripts của gói và tệp nguồn mà pkg_*.sh chép vào đó.
SOURCES = {
    "postinstall": "autostart_postinstall.sh",
    "update_helper_install": "update_helper_postinstall.sh",
    "uninstall": "uninstall.sh",
}


class PackageScriptsTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.scripts = Path(self.directory.name)
        for name, source in SOURCES.items():
            shutil.copy(MACOS_SCRIPTS / source, self.scripts / name)
            (self.scripts / name).chmod(0o755)

    def tearDown(self):
        self.directory.cleanup()

    def problems(self):
        return gate.check_package_scripts("test.pkg", self.scripts)

    def test_scripts_from_the_repository_pass(self):
        self.assertEqual(self.problems(), [])

    def test_missing_uninstaller_is_reported(self):
        (self.scripts / "uninstall").unlink()
        self.assertEqual(self.problems(), ["test.pkg: Scripts/uninstall is missing"])

    def test_symlinked_script_is_reported(self):
        target = self.scripts / "real_uninstall"
        (self.scripts / "uninstall").rename(target)
        (self.scripts / "uninstall").symlink_to(target)
        self.assertEqual(self.problems(), ["test.pkg: Scripts/uninstall is missing"])

    def test_postinstall_that_skips_the_helper_is_reported(self):
        (self.scripts / "postinstall").write_bytes(b"#!/bin/bash\nexit 0\n")
        self.assertEqual(self.problems(),
                         ["test.pkg: Scripts/postinstall does not run Scripts/update_helper_install"])

    def test_commented_out_helper_call_is_reported(self):
        postinstall = self.scripts / "postinstall"
        postinstall.write_bytes(postinstall.read_bytes().replace(gate.HELPER_INSTALL_CALL,
                                                                 b"# " + gate.HELPER_INSTALL_CALL))
        self.assertEqual(self.problems(),
                         ["test.pkg: Scripts/postinstall does not run Scripts/update_helper_install"])

    def test_nested_helper_call_is_reported(self):
        original = (self.scripts / "postinstall").read_bytes()
        # Thụt lề hay không thì bash cũng không chạy lời gọi nằm trong "if false".
        for indent in (b"", b"    "):
            with self.subTest(indent=indent):
                (self.scripts / "postinstall").write_bytes(original.replace(
                    gate.HELPER_INSTALL_CALL,
                    b"if false; then\n" + indent + gate.HELPER_INSTALL_CALL + b"\nfi"))
                self.assertEqual(self.problems(),
                                 ["test.pkg: Scripts/postinstall does not run Scripts/update_helper_install"])

    def test_helper_call_after_exit_is_reported(self):
        postinstall = self.scripts / "postinstall"
        postinstall.write_bytes(postinstall.read_bytes().replace(
            gate.HELPER_INSTALL_CALL, b"exit 0\n" + gate.HELPER_INSTALL_CALL))
        self.assertEqual(self.problems(),
                         ["test.pkg: Scripts/postinstall does not run Scripts/update_helper_install"])

    def test_script_without_execute_bit_is_reported(self):
        (self.scripts / "update_helper_install").chmod(0o644)
        self.assertEqual(self.problems(),
                         ["test.pkg: Scripts/update_helper_install is not an executable bash script"])


if __name__ == "__main__":
    unittest.main()
