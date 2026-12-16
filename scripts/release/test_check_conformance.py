"""Kiểm thử phần kiểm Scripts, helper cập nhật, weak import và runtime Slint của gói macOS cùng báo cáo kiểm kết
nối signaling, smoke cập nhật và smoke phát hành trong check_conformance.py.

Chạy: python3 -B -m unittest discover -s scripts/release -p test_check_conformance.py
"""

import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().with_name("check_conformance.py")
spec = importlib.util.spec_from_file_location("check_conformance", SCRIPT)
gate = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gate)
# Script ghi báo cáo smoke phát hành: test dùng chính build_report của nó để hai bên không lệch định dạng.
SMOKE_SCRIPT = Path(__file__).resolve().parents[1] / "verify" / "release_smoke.py"
smoke_spec = importlib.util.spec_from_file_location("release_smoke", SMOKE_SCRIPT)
release_smoke = importlib.util.module_from_spec(smoke_spec)
smoke_spec.loader.exec_module(release_smoke)

MACOS_SCRIPTS = Path(__file__).resolve().parents[2] / "apps" / "desktop" / "scripts" / "macos"
HELPER_PLIST = (Path(__file__).resolve().parents[2] / "apps" / "desktop" / "resources" / "macos" /
                f"{gate.HELPER_LABEL}.plist")
# Tên trong phần Scripts của gói và tệp nguồn mà pkg_*.sh chép vào đó.
SOURCES = {
    "postinstall": "autostart_postinstall.sh",
    "update_helper_install": "update_helper_postinstall.sh",
    "uninstall": "uninstall.sh",
}
# Gói macOS chỉ được kiểm trên macOS; NTFS dưới Git Bash không giữ bit thực thi mà các ca này cần.
POSIX_MODES = unittest.skipIf(os.name == "nt", "needs POSIX execute bits, which NTFS does not keep")


@POSIX_MODES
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

    def test_uninstaller_that_keeps_the_microphone_is_reported(self):
        uninstall = self.scripts / "uninstall"
        original = uninstall.read_bytes()
        for wanted in gate.UNINSTALL_MICROPHONE_LINES:
            with self.subTest(line=wanted):
                # Comment hoá dòng đó: script vẫn chạy được nhưng micrô ảo ở lại sau khi gỡ.
                uninstall.write_bytes(original.replace(wanted, b"# " + wanted))
                self.assertEqual(self.problems(),
                                 ["test.pkg: Scripts/uninstall does not remove the virtual microphone driver"])

    def test_script_without_execute_bit_is_reported(self):
        (self.scripts / "update_helper_install").chmod(0o644)
        self.assertEqual(self.problems(),
                         ["test.pkg: Scripts/update_helper_install is not an executable bash script"])



class SignalingReportTest(unittest.TestCase):
    VERSION = "v1.7.7-8-20261130"

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.dist = Path(self.directory.name)
        self.report = {
            "format": 1,
            "app_version": self.VERSION[1:],
            "platform": "windows",
            "endpoint": gate.SIGNALING_ENDPOINT,
            "reached": gate.SIGNALING_STAGE,
            "ok": True,
            "error": "",
            "signal_status": "connecting",
            "elapsed_ms": 600,
        }

    def tearDown(self):
        self.directory.cleanup()

    def problems(self, report=None, platform="windows"):
        path = self.dist / "gate" / "signaling" / "windows.json"
        if report is not None:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(report if isinstance(report, str) else json.dumps(report), encoding="utf-8")
        return gate.check_signaling(platform, self.dist, self.VERSION)

    def test_passing_report_has_no_problems(self):
        self.assertEqual(self.problems(self.report), [])

    def test_missing_report_is_reported(self):
        self.assertEqual(self.problems(), [
            "windows: gate/signaling/windows.json is missing; the build did not run the packaged app "
            "against the signaling server"])

    def test_unreadable_report_is_reported(self):
        problems = self.problems("{")
        self.assertEqual(len(problems), 1)
        self.assertTrue(problems[0].startswith("windows: gate/signaling/windows.json is unreadable"))

    def test_unknown_format_is_reported(self):
        for report in ([], {**self.report, "format": 2}):
            with self.subTest(report=report):
                self.assertEqual(self.problems(report),
                                 ["windows: gate/signaling/windows.json has an unknown format"])

    def test_failed_check_names_the_stage_and_error(self):
        # Đúng tình huống của v1.7.7-7: TLS qua được nhưng ID bị từ chối và app không xin ID mới.
        report = {**self.report, "ok": False, "reached": "password_sent",
                  "error": "app did not request a replacement ID for a rejected ID"}
        self.assertEqual(self.problems(report), [
            "windows: the packaged app did not reach the signaling server (stopped at "
            "'password_sent': app did not request a replacement ID for a rejected ID)"])

    def test_skipped_check_is_reported(self):
        # Báo cáo do script build ghi khi không chạy app: chỉ có format, platform và lý do.
        report = {"format": 1, "platform": "windows", "reached": "none", "ok": False,
                  "skipped": True, "error": "this commit has no --signaling-check mode"}
        self.assertEqual(self.problems(report), [
            "windows: the build did not run the signaling check: "
            "this commit has no --signaling-check mode"])

    def test_skipped_must_be_a_boolean(self):
        # "skipped" khác True không được che các lỗi thật của báo cáo.
        report = {**self.report, "ok": False, "skipped": "false", "reached": "none",
                  "error": "timed out"}
        self.assertEqual(self.problems(report), [
            "windows: the packaged app did not reach the signaling server (stopped at "
            "'none': timed out)"])

    def test_ok_without_the_final_stage_is_reported(self):
        report = {**self.report, "reached": "replacement_requested"}
        self.assertEqual(len(self.problems(report)), 1)

    def test_ok_must_be_a_boolean(self):
        report = {**self.report, "ok": "true"}
        self.assertEqual(len(self.problems(report)), 1)

    def test_stale_or_foreign_report_is_reported(self):
        report = {**self.report, "app_version": "1.7.7-7-20261129", "platform": "linux",
                  "endpoint": gate.UPSTREAM_SIGNALING_HOST + ":9099"}
        self.assertEqual(self.problems(report), [
            "windows: gate/signaling/windows.json comes from app version '1.7.7-7-20261129', "
            "not 1.7.7-8-20261130",
            "windows: gate/signaling/windows.json comes from platform 'linux'",
            f"windows: gate/signaling/windows.json checked '{gate.UPSTREAM_SIGNALING_HOST}:9099', "
            f"not {gate.SIGNALING_ENDPOINT}",
        ])



@POSIX_MODES
class HelperOwnerTest(unittest.TestCase):
    """Trình dọn dẹp chỉ giữ LaunchDaemon helper khi bundle có Contents/Library/LaunchServices/<label>."""

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.app = Path(self.directory.name) / "CrossDesk.app"
        (self.app / "Contents" / "Resources").mkdir(parents=True)
        shutil.copy(HELPER_PLIST, self.app / "Contents" / "Resources" / HELPER_PLIST.name)
        (self.app / gate.HELPER_BUNDLE_PATH).parent.mkdir(parents=True)
        (self.app / gate.HELPER_BUNDLE_PATH).write_bytes(b"helper")

    def tearDown(self):
        self.directory.cleanup()

    def problems(self):
        return gate.check_helper_owner("test.pkg", self.app)

    def edit_plist(self, **changes):
        path = self.app / "Contents" / "Resources" / HELPER_PLIST.name
        plist = plistlib.loads(path.read_bytes())
        for key, value in changes.items():
            if value is None:
                plist.pop(key)
            else:
                plist[key] = value
        path.write_bytes(plistlib.dumps(plist))

    def test_repository_layout_passes(self):
        self.assertEqual(self.problems(), [])

    def test_missing_launch_services_helper_is_reported(self):
        (self.app / gate.HELPER_BUNDLE_PATH).unlink()
        self.assertEqual(self.problems(), [
            "test.pkg: Contents/Library/LaunchServices/cn.crossdesk.app.update-helper is missing, so "
            "cleaners such as Mole treat the helper LaunchDaemon as orphaned and delete it",
        ])

    def test_symlinked_helper_is_reported(self):
        helper = self.app / gate.HELPER_BUNDLE_PATH
        target = helper.with_name("real-helper")
        helper.rename(target)
        helper.symlink_to(target.name)
        self.assertEqual(len(self.problems()), 1)

    def test_helper_left_in_contents_macos_is_reported(self):
        # Bố cục của v1.7.7-7 tới v1.7.8-1, khiến Mole 1.43 xóa plist của helper.
        (self.app / gate.HELPER_BUNDLE_PATH).unlink()
        (self.app / "Contents" / "MacOS").mkdir()
        (self.app / gate.LEGACY_HELPER_BUNDLE_PATH).write_bytes(b"helper")
        self.assertEqual(len(self.problems()), 2)
        self.assertIn("test.pkg: the update helper is still in Contents/MacOS/crossdesk_update_helper",
                      self.problems())

    def test_program_that_does_not_match_the_bundle_is_reported(self):
        self.edit_plist(Program="/Library/PrivilegedHelperTools/cn.crossdesk.app.helper")
        self.assertEqual(self.problems(), [
            "test.pkg: the helper launchd property list must run "
            "/Library/PrivilegedHelperTools/cn.crossdesk.app.update-helper under the label "
            "cn.crossdesk.app.update-helper",
        ])

    def test_missing_association_is_reported(self):
        self.edit_plist(AssociatedBundleIdentifiers=None)
        self.assertEqual(self.problems(), [
            "test.pkg: the helper launchd property list is not associated with cn.crossdesk.app",
        ])

    def test_unreadable_plist_is_reported(self):
        (self.app / "Contents" / "Resources" / HELPER_PLIST.name).write_bytes(b"not a plist")
        self.assertEqual(len(self.problems()), 1)
        self.assertIn("cannot read", self.problems()[0])

    def test_postinstall_reads_the_helper_from_the_same_place(self):
        # Script cài helper chép từ đúng vị trí mà gate kiểm; lệch nhau thì helper bị gỡ ở lần cài.
        script = (MACOS_SCRIPTS / "update_helper_postinstall.sh").read_text(encoding="utf-8")
        self.assertIn("LABEL=" + gate.HELPER_LABEL + "\n", script)
        self.assertIn('HELPER_SOURCE="$APP/Contents/Library/LaunchServices/$LABEL"\n', script)
        self.assertIn('expected_digest "$LABEL"', script)


PACKAGE_TOOLS = sys.platform == "darwin" and all(shutil.which(tool) for tool in
                                                 ("clang", "pkgbuild", "productbuild"))


def build_package(root, library_name, library_source, helper_path=None):
    """Dựng một gói .pkg tối giản có CrossDesk.app với một dylib biên dịch từ library_source.

    helper_path (tương đối với CrossDesk.app) đặt thêm helper cập nhật cùng plist của nó vào bundle.
    """
    contents = root / "payload" / "CrossDesk.app" / "Contents"
    (contents / "MacOS").mkdir(parents=True)
    (contents / "Frameworks").mkdir()
    program = root / "main.c"
    program.write_text("int main(void) { return 0; }\n", encoding="utf-8")
    for name in ("CrossDesk", "crossdesk_updater"):
        subprocess.run(["clang", "-o", str(contents / "MacOS" / name), str(program)], check=True)
    if helper_path is not None:
        helper = contents.parent / helper_path
        helper.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["clang", "-o", str(helper), str(program)], check=True)
        (contents / "Resources").mkdir()
        shutil.copy(HELPER_PLIST, contents / "Resources" / HELPER_PLIST.name)
    library = root / "library.c"
    library.write_text(library_source, encoding="utf-8")
    subprocess.run(["clang", "-dynamiclib", "-o", str(contents / "Frameworks" / library_name),
                    str(library)], check=True)
    component = root / "component.pkg"
    package = root / "CrossDesk-test.pkg"
    subprocess.run(["pkgbuild", "--root", str(root / "payload"), "--identifier",
                    "test.crossdesk.gate", "--version", "1", "--install-location", "/Applications",
                    str(component)], check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["productbuild", "--package", str(component), str(package)], check=True,
                   stdout=subprocess.DEVNULL)
    return package


class WeakImportsTest(unittest.TestCase):
    # Đầu ra `nm -m` của file thực thi v1.7.7-8: glib weak-import pipe2, còn VideoToolbox thì được phép.
    NM_OUTPUT = (
        "                 (undefined) weak external __availability_version_check (from libSystem)\n"
        "                 (undefined) weak external _kVTCompressionPropertyKey_SpatialAdaptiveQPLevel "
        "(from VideoToolbox)\n"
        "                 (undefined) weak external _pipe2 (from libSystem)\n"
        "                 (undefined) external _pipe (from libSystem)\n"
    )

    def test_pipe2_is_reported(self):
        self.assertEqual(gate.libsystem_weak_imports(self.NM_OUTPUT), ["_pipe2"])

    def test_availability_check_other_libraries_and_strong_imports_pass(self):
        output = "".join(line for line in self.NM_OUTPUT.splitlines(keepends=True) if "_pipe2" not in line)
        self.assertEqual(gate.libsystem_weak_imports(output), [])

    @unittest.skipUnless(sys.platform == "darwin" and shutil.which("clang"), "needs clang on macOS")
    def test_weak_import_in_a_real_binary_is_reported(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "weak.c"
            binary = Path(directory) / "weak"
            # pipe có trong mọi SDK; khai báo weak_import cho nó giống hệt cách SDK mới khai báo pipe2.
            source.write_text("extern int pipe(int fds[2]) __attribute__((weak_import));\n"
                              "int main(void) { int fds[2]; return pipe(fds); }\n", encoding="utf-8")
            subprocess.run(["clang", "-o", str(binary), str(source)], check=True)
            self.assertEqual(gate.check_macos_weak_imports("test.pkg:weak", binary), [
                "test.pkg:weak: weak-imports _pipe from libSystem; on macOS releases without them "
                "an unchecked call jumps to address 0",
            ])
            source.write_text("extern int pipe(int fds[2]);\n"
                              "int main(void) { int fds[2]; return pipe(fds); }\n", encoding="utf-8")
            subprocess.run(["clang", "-o", str(binary), str(source)], check=True)
            self.assertEqual(gate.check_macos_weak_imports("test.pkg:weak", binary), [])

    @unittest.skipUnless(PACKAGE_TOOLS, "needs clang, pkgbuild and productbuild on macOS")
    def test_weak_import_in_a_bundled_dylib_fails_the_package(self):
        # glib nằm trong file thực thi, nhưng một thư viện khác có thể được đóng gói thành dylib; gate
        # phải mở gói thật và kiểm cả Contents/Frameworks, không chỉ file thực thi.
        with tempfile.TemporaryDirectory() as directory:
            package = build_package(Path(directory), "libweak.dylib",
                                    "extern int pipe(int fds[2]) __attribute__((weak_import));\n"
                                    "int open_pipe(int fds[2]) { return pipe(fds); }\n")
            _, problems = gate.macos_binaries(package)
            weak = [problem for problem in problems if "weak-imports" in problem]
            self.assertEqual(weak, [
                "CrossDesk-test.pkg:libweak.dylib: weak-imports _pipe from libSystem; on macOS releases "
                "without them an unchecked call jumps to address 0",
            ])


class SlintMetalPatchTest(unittest.TestCase):
    PROBLEM = ("test.pkg:libslint_cpp.dylib: carries the unpatched Slint Metal renderer, which stops "
               "redrawing a window while the screen is locked and leaves it stale after unlock")

    def test_unpatched_runtime_is_reported(self):
        data = b"\0prefix\0" + gate.UNPATCHED_SLINT_METAL_ERROR + b"\0suffix"
        self.assertEqual(gate.check_slint_metal_patch("test.pkg:libslint_cpp.dylib", data), [self.PROBLEM])

    def test_patched_runtime_passes(self):
        # Bản vá vẫn giữ các thông báo lỗi khác của renderer Metal.
        data = b"\0Skia Metal Renderer: Failed to create command buffer\0"
        self.assertEqual(gate.check_slint_metal_patch("test.pkg:libslint_cpp.dylib", data), [])

    def test_error_quoted_in_release_notes_passes(self):
        # Release notes nhúng trong file thực thi chính được trích nguyên văn lỗi cũ.
        notes = b"- Fixed \"" + gate.UNPATCHED_SLINT_METAL_ERROR + b"\" after unlock"
        data = b"\0code\0" + gate.NOTES_MARKER + notes + b"\0more code\0"
        self.assertEqual(gate.check_slint_metal_patch("test.pkg:CrossDesk", data), [])

    def test_unpatched_runtime_next_to_release_notes_is_reported(self):
        # Chuỗi lỗi nằm ngoài vùng notes, trước hoặc sau nó, vẫn bị báo.
        notes = gate.NOTES_MARKER + b"- Changes\0"
        error = gate.UNPATCHED_SLINT_METAL_ERROR
        for data in (b"\0" + error + b"\0" + notes, notes + error + b"\0",
                     notes + b"\0" + notes + error):
            self.assertEqual(gate.check_slint_metal_patch("test.pkg:libslint_cpp.dylib", data),
                             [self.PROBLEM])

    def test_notes_without_terminator_do_not_hide_the_rest(self):
        # Marker không có NUL theo sau thì phần sau marker vẫn được kiểm.
        data = b"\0" + gate.NOTES_MARKER + b"- Changes " + gate.UNPATCHED_SLINT_METAL_ERROR
        self.assertEqual(gate.check_slint_metal_patch("test.pkg:libslint_cpp.dylib", data),
                         [self.PROBLEM])

    def test_removing_notes_does_not_join_strings(self):
        # Hai nửa chuỗi lỗi kẹp một vùng notes không được ghép lại thành chuỗi lỗi.
        error = gate.UNPATCHED_SLINT_METAL_ERROR
        data = error[:20] + gate.NOTES_MARKER + b"- Changes\0" + error[20:]
        self.assertEqual(gate.check_slint_metal_patch("test.pkg:CrossDesk", data), [])

    @unittest.skipUnless(PACKAGE_TOOLS, "needs clang, pkgbuild and productbuild on macOS")
    def test_unpatched_dylib_fails_the_package(self):
        # Gate phải đọc dylib trong Contents/Frameworks của gói thật, nơi runtime Slint được đóng gói.
        message = gate.UNPATCHED_SLINT_METAL_ERROR.decode("ascii")
        with tempfile.TemporaryDirectory() as directory:
            package = build_package(Path(directory), "libslint_cpp.dylib",
                                    f'const char* next_drawable_error(void) {{ return "{message}"; }}\n')
            _, problems = gate.macos_binaries(package)
            self.assertIn(self.PROBLEM.replace("test.pkg", package.name), problems)
        with tempfile.TemporaryDirectory() as directory:
            package = build_package(Path(directory), "libslint_cpp.dylib",
                                    "const char* next_drawable_error(void) { return 0; }\n")
            _, problems = gate.macos_binaries(package)
            self.assertEqual([problem for problem in problems if "Slint" in problem], [])


class HelperPackageLayoutTest(unittest.TestCase):
    @unittest.skipUnless(PACKAGE_TOOLS, "needs clang, pkgbuild and productbuild on macOS")
    def test_gate_reads_the_helper_location_from_the_package(self):
        # Gate phải mở payload thật của gói: helper ở Contents/MacOS như v1.7.8-1 thì gói bị chặn,
        # helper ở Contents/Library/LaunchServices thì phần kiểm chủ sở hữu không báo gì.
        def owner_problems(helper_path):
            with tempfile.TemporaryDirectory() as directory:
                package = build_package(Path(directory), "libplain.dylib",
                                        "int plain(void) { return 0; }\n", helper_path)
                _, problems = gate.macos_binaries(package)
                return [problem for problem in problems
                        if "LaunchServices" in problem or "still in" in problem], package.name

        problems, name = owner_problems(gate.LEGACY_HELPER_BUNDLE_PATH)
        self.assertEqual(problems, [
            f"{name}: Contents/Library/LaunchServices/cn.crossdesk.app.update-helper is missing, so "
            "cleaners such as Mole treat the helper LaunchDaemon as orphaned and delete it",
            f"{name}: the update helper is still in Contents/MacOS/crossdesk_update_helper",
        ])
        problems, _ = owner_problems(gate.HELPER_BUNDLE_PATH)
        self.assertEqual(problems, [])



class UpdateSmokeReportTest(unittest.TestCase):
    VERSION = "v9.9.9-1-20991231"
    NAME = "gate/macos-update-smoke.json"

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.dist = Path(self.directory.name)
        self.report = {
            "format": 1,
            "ok": True,
            "skipped": False,
            "error": "",
            "version": self.VERSION[1:],
            "previous_version": "9.9.8",
            "authorization_detector_seen": True,
            "authorization_events_seen": 3,
            "authorization_events_from_smoke": [],
            "installed_app_unchanged": True,
        }

    def tearDown(self):
        self.directory.cleanup()

    def problems(self, report=None, platform="macos"):
        path = self.dist / "gate" / "macos-update-smoke.json"
        if report is not None:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(report if isinstance(report, str) else json.dumps(report), encoding="utf-8")
        return gate.check_update_smoke(platform, self.dist, self.VERSION)

    def test_passing_report_has_no_problems(self):
        self.assertEqual(self.problems(self.report), [])

    def test_only_macos_needs_the_report(self):
        for platform in ("windows", "linux"):
            with self.subTest(platform=platform):
                self.assertEqual(self.problems(platform=platform), [])

    def test_missing_or_broken_report_is_reported(self):
        self.assertEqual(self.problems(), [
            f"macos: {self.NAME} is missing; the build did not update from the previous release"])
        self.assertTrue(self.problems("{")[0].startswith(f"macos: {self.NAME} is unreadable"))
        for report in ([], {**self.report, "format": 2}):
            with self.subTest(report=report):
                self.assertEqual(self.problems(report), [f"macos: {self.NAME} has an unknown format"])

    def test_skipped_smoke_is_reported(self):
        # Gói chưa ký thì build_macos.sh không chạy smoke, chỉ ghi lý do.
        report = {"format": 1, "ok": False, "skipped": True, "error": "the package is not signed"}
        self.assertEqual(self.problems(report), [
            "macos: the build did not run the update smoke: the package is not signed"])

    def test_authorization_prompt_fails_even_when_ok(self):
        # Lớp lỗi 2026-11-29 và 2026-12-02: cập nhật xong nhưng có hỏi mật khẩu quản trị.
        report = {**self.report, "authorization_events_from_smoke": ["authd: Succeeded authorizing right"]}
        self.assertEqual(self.problems(report), [f"macos: the update asked macOS for authorization ({self.NAME})"])
        report = {**self.report}
        del report["authorization_events_from_smoke"]
        self.assertEqual(len(self.problems(report)), 1)

    def test_smoke_that_cannot_see_prompts_is_reported(self):
        # Luồng log không thấy authd thì "0 lần hỏi mật khẩu" chỉ là không nhìn thấy gì.
        expected = ["macos: the update smoke could not show that it would notice a password prompt"]
        for value in (False, "true", None):
            with self.subTest(value=value):
                self.assertEqual(self.problems({**self.report, "authorization_detector_seen": value}), expected)
        report = {**self.report}
        del report["authorization_detector_seen"]
        self.assertEqual(self.problems(report), expected)

    def test_failed_stale_or_intrusive_smoke_is_reported(self):
        report = {**self.report, "ok": "true", "version": "9.9.8", "installed_app_unchanged": False,
                  "error": "the update from 9.9.8 to 9.9.9 failed (exit 1)"}
        self.assertEqual(self.problems(report), [
            f"macos: {self.NAME} comes from version '9.9.8', not 9.9.9-1-20991231",
            "macos: the update from the previous release failed: the update from 9.9.8 to 9.9.9 failed (exit 1)",
            "macos: the update smoke changed /Applications/CrossDesk.app",
        ])


class ReleaseSmokeReportTest(unittest.TestCase):
    VERSION = "v9.9.9-1-20991231"

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.dist = Path(self.directory.name)
        reports = {
            "host": {"state": "passed", "input_events": 10, "input_ok": True, "typing_ok": True, "clipboard_ok": True,
                     "recover_ok": True, "restore_ok": True},
            "controller": {"state": "passed", "frames": 60, "frame_width": 1280, "frame_height": 720,
                           "resize_ok": True, "switch_ok": True, "follow_ok": True, "match_ok": True,
                           "exact_ok": True,
                           "input_ok": True, "clipboard_ok": True},
        }
        self.report = release_smoke.build_report(self.VERSION[1:], release_smoke.MIN_FRAMES, reports, [], True)

    def tearDown(self):
        self.directory.cleanup()

    def problems(self, report=None, platform="windows"):
        path = self.dist / "gate" / "release-smoke" / f"{platform}.json"
        if report is not None:
            if isinstance(report, dict):
                report = json.dumps(report)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(report, encoding="utf-8")
        return gate.check_release_smoke(platform, self.dist, self.VERSION)

    def passing(self, platform):
        return {**self.report, "platform": platform}

    def test_report_written_by_the_smoke_passes(self):
        for platform in ("macos", "windows"):
            with self.subTest(platform=platform):
                self.assertEqual(self.problems(self.passing(platform), platform), [])

    def test_script_and_gate_agree_on_the_release_floor(self):
        self.assertEqual(release_smoke.MIN_FRAMES, gate.RELEASE_SMOKE_MIN_FRAMES)
        self.assertEqual((release_smoke.WIDTH, release_smoke.HEIGHT), gate.RELEASE_SMOKE_SIZE)

    def test_linux_needs_no_report(self):
        self.assertEqual(self.problems(platform="linux"), [])

    def test_missing_or_broken_report_is_reported(self):
        name = "gate/release-smoke/macos.json"
        self.assertEqual(self.problems(platform="macos"), [
            f"macos: {name} is missing; the build did not connect two copies of the packaged app"])
        self.assertTrue(self.problems("{", "macos")[0].startswith(f"macos: {name} is unreadable"))
        for report in ("[]", json.dumps({**self.passing("macos"), "format": 2})):
            with self.subTest(report=report):
                self.assertEqual(self.problems(report, "macos"), [f"macos: {name} has an unknown format"])

    def test_skipped_smoke_is_reported(self):
        # Báo cáo build.ps1 ghi khi phiên build không có quyền admin: không được tính là đạt.
        report = {"format": 1, "platform": "windows", "ok": False, "skipped": True,
                  "error": "the build session is not elevated"}
        self.assertEqual(self.problems(report), [
            "windows: the build did not run the release smoke: the build session is not elevated"])

    def test_failed_smoke_names_the_first_problem(self):
        report = {**self.passing("windows"), "ok": False, "error": "controller: timeout frames"}
        self.assertEqual(self.problems(report), [
            "windows: two copies of the packaged app failed the release smoke: controller: timeout frames"])

    def test_stale_or_foreign_report_is_reported(self):
        name = "gate/release-smoke/windows.json"
        report = {**self.passing("macos"), "version": "9.9.8"}
        self.assertEqual(self.problems(json.dumps(report)), [
            f"windows: {name} comes from version '9.9.8', not 9.9.9-1-20991231",
            f"windows: {name} comes from platform 'macos'",
        ])

    def test_too_few_or_wrong_size_frames_fail_even_when_ok(self):
        # Một lượt chạy với --min-frames thấp hơn ngưỡng phát hành vẫn ghi ok, cổng phải tự kiểm lại.
        name = "gate/release-smoke/windows.json"
        for frames in (59, None, True, "60"):
            with self.subTest(frames=frames):
                self.assertEqual(self.problems({**self.passing("windows"), "frames": frames}), [
                    f"windows: the controller decoded {frames!r} frames, fewer than 60 ({name})"])
        self.assertEqual(self.problems({**self.passing("windows"), "frame_height": 360}), [
            f"windows: the controller decoded 1280x360 frames, not 1280x720 ({name})"])

    def test_every_round_trip_flag_must_be_true(self):
        # Danh sách cờ lấy từ báo cáo mà script smoke ghi, không lấy từ cổng: bỏ một cờ khỏi cổng thì phép thử
        # này vẫn còn nguyên và phải đỏ.
        report = self.passing("windows")
        flags = sorted(key for key, value in report.items() if value is True)
        self.assertEqual(flags, ["clipboard_round_trip_ok", "clipboard_to_host_ok", "exact_ok", "firewall_checked",
                                 "follow_ok",
                                 "input_ok", "match_ok", "ok", "recover_ok", "resize_ok", "restore_ok",
                                 "switch_ok", "typing_ok"])
        for key in flags:
            for value in (False, None, "true"):
                with self.subTest(key=key, value=value):
                    self.assertNotEqual(self.problems({**report, key: value}), [])
        for key, message in gate.RELEASE_SMOKE_FLAGS:
            for value in (False, None, "true"):
                with self.subTest(key=key, value=value):
                    self.assertEqual(self.problems({**self.passing("windows"), key: value}), [
                        f"windows: {message} (gate/release-smoke/windows.json)"])

    def test_build_report_maps_the_app_reports(self):
        # Mỗi cờ của cổng lấy từ đúng vai: input và clipboard tới host, khung và clipboard khứ hồi ở điều khiển.
        reports = {"host": {"input_ok": True, "clipboard_ok": False},
                   "controller": {"frames": 61, "frame_width": 1280, "frame_height": 720, "clipboard_ok": True}}
        report = release_smoke.build_report("9.9.9", 60, reports, ["host: failed clipboard"], False)
        self.assertEqual((report["ok"], report["error"], report["frames"], report["input_ok"],
                          report["clipboard_to_host_ok"], report["clipboard_round_trip_ok"],
                          report["firewall_checked"]),
                         (False, "host: failed clipboard", 61, True, False, True, False))


def tar_gz(entries):
    """Tarball gzip với các tệp thường đặt tên dạng ./<đường dẫn>, như dpkg-deb ghi."""
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w:gz") as archive:
        for name, data in entries.items():
            info = tarfile.TarInfo("./" + name)
            info.size = len(data)
            info.mode = 0o755
            archive.addfile(info, io.BytesIO(data))
        link = tarfile.TarInfo("./usr/bin/CrossDesk")
        link.type = tarfile.SYMTYPE
        link.linkname = "crossdesk"
        archive.addfile(link)
    return buffer.getvalue()


def write_deb(path, files, md5sums):
    """Ghi một gói .deb nhỏ (định dạng ar) với control.tar.gz và data.tar.gz; md5sums None thì bỏ tệp đó."""
    control = {"control": b"Package: crossdesk\nDepends: " +
               ", ".join(gate.LINUX_RUNTIME_DEPENDS).encode("ascii") + b"\n"}
    if md5sums is not None:
        control["md5sums"] = md5sums.encode("utf-8")
    output = bytearray(b"!<arch>\n")
    for name, data in (("debian-binary", b"2.0\n"), ("control.tar.gz", tar_gz(control)),
                       ("data.tar.gz", tar_gz(files))):
        output += f"{name + '/':<16}{0:<12}{0:<6}{0:<6}{100644:<8}{len(data):<10}`\n".encode("ascii")
        output += data + (b"\n" if len(data) % 2 else b"")
    path.write_bytes(bytes(output))


def md5sums_of(files):
    """md5sums như lệnh trong package_deb.sh ghi: tên đã sắp xếp, hai dấu cách, xuống dòng cuối."""
    return "".join(f"{hashlib.md5(files[name]).hexdigest()}  {name}\n" for name in sorted(files))


class DebMd5sumsTest(unittest.TestCase):
    """Updater Linux từ chối cập nhật khi dpkg không đối chiếu được bản cài với DEBIAN/md5sums."""

    def setUp(self):
        self.files = {
            "usr/bin/crossdesk": b"#!/bin/sh\nexec /usr/lib/crossdesk/crossdesk-bin\n",
            "usr/lib/crossdesk/crossdesk-bin": b"app",
            "usr/lib/crossdesk/crossdesk_updater": b"helper",
            gate.SLINT_RUNTIME_PATH: b"slint " + gate.SYSTEM_FONTCONFIG.encode("ascii"),
            "usr/lib/crossdesk/package-name": b"crossdesk\n",
            "usr/share/applications/crossdesk.desktop": b"[Desktop Entry]\n",
        }
        self.directory = tempfile.TemporaryDirectory()
        self.package = Path(self.directory.name) / "crossdesk-linux-amd64-v1.0.0-1-20260101.deb"

    def tearDown(self):
        self.directory.cleanup()

    def problems(self, md5sums):
        write_deb(self.package, self.files, md5sums)
        binaries, problems = gate.linux_binaries(self.package)
        self.assertEqual(len(binaries), 2)
        return [problem for problem in problems if ":md5sums:" in problem]

    def test_checksums_of_every_file_pass(self):
        self.assertEqual(self.problems(md5sums_of(self.files)), [])

    def test_package_without_md5sums_fails(self):
        problems = self.problems(None)
        self.assertEqual(len(problems), 1)
        self.assertIn("DEBIAN/md5sums is missing", problems[0])

    def test_unlisted_file_fails(self):
        listed = dict(self.files)
        del listed["usr/share/applications/crossdesk.desktop"]
        self.assertEqual(self.problems(md5sums_of(listed)),
                         [f"{self.package.name}:md5sums: md5sums has no checksum for "
                          "usr/share/applications/crossdesk.desktop"])

    def test_file_the_updater_verifies_must_be_listed(self):
        listed = dict(self.files)
        del listed["usr/lib/crossdesk/crossdesk_updater"]
        problems = self.problems(md5sums_of(listed))
        self.assertTrue(any("must cover usr/lib/crossdesk/crossdesk_updater" in item for item in problems),
                        problems)

    def test_stale_checksum_fails(self):
        # md5sums dựng trước khi package-name đổi sang tên gói thứ hai.
        stale = dict(self.files, **{"usr/lib/crossdesk/package-name": b"crossde[REDACTED-SECRET-c8f29ee3]"})
        self.assertEqual(self.problems(md5sums_of(stale)),
                         [f"{self.package.name}:md5sums: md5sums checksum of usr/lib/crossdesk/package-name "
                          "does not match the packaged file"])

    def test_control_files_and_links_are_not_package_files(self):
        listed = md5sums_of(self.files) + f"{'0' * 32}  DEBIAN/postinst\n{'0' * 32}  usr/bin/CrossDesk\n"
        self.assertEqual(self.problems(listed),
                         [f"{self.package.name}:md5sums: md5sums lists DEBIAN/postinst, which the package "
                          "does not hold as a file",
                          f"{self.package.name}:md5sums: md5sums lists usr/bin/CrossDesk, which the package "
                          "does not hold as a file"])

    def test_malformed_or_unterminated_lines_fail(self):
        good = md5sums_of(self.files)
        one_space = good.replace("  usr/lib/crossdesk/package-name", " usr/lib/crossdesk/package-name")
        self.assertTrue(any("is not '<md5>  <path>'" in item for item in self.problems(one_space)))
        self.assertTrue(any("does not end with a newline" in item for item in self.problems(good[:-1])))
        twice = good + good.splitlines(keepends=True)[0]
        self.assertTrue(any("twice" in item for item in self.problems(twice)))

    def test_checksums_written_by_package_deb_sh_pass(self):
        # Chạy đúng lệnh dựng md5sums của package_deb.sh trên một cây giống gói (cần find và md5sum của GNU).
        script = (Path(__file__).resolve().parents[2] / "apps" / "desktop" / "scripts" / "linux" /
                  "package_deb.sh").read_text(encoding="utf-8")
        start = script.index('    (cd "$DEB_DIR" && find')
        command = script[start:script.index("\n", script.index('> "$DEBIAN_DIR/md5sums"', start))]
        if os.name == "nt" or shutil.which("md5sum") is None or subprocess.run(
                ["find", ".", "-maxdepth", "0", "-printf", ""], capture_output=True).returncode != 0:
            self.skipTest("needs GNU find and md5sum")
        root = Path(self.directory.name) / "root"
        for name, data in self.files.items():
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            (root / name).write_bytes(data)
        (root / "usr/bin/CrossDesk").symlink_to("crossdesk")
        (root / "DEBIAN").mkdir()
        (root / "DEBIAN" / "postinst").write_bytes(b"#!/bin/sh\n")
        subprocess.run(["bash", "-euo", "pipefail", "-c", command], check=True,
                       env=dict(os.environ, DEB_DIR=str(root), DEBIAN_DIR=str(root / "DEBIAN")))
        written = (root / "DEBIAN" / "md5sums").read_text(encoding="utf-8")
        self.assertEqual(written, md5sums_of(self.files))
        self.assertEqual(self.problems(written), [])


if __name__ == "__main__":
    unittest.main()
