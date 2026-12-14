"""Kiểm thử macos_update_smoke.py: đọc log authd, quy sự kiện về smoke, import bị cấm, chọn bản trước.

Chạy: python3 -B -m unittest discover -s scripts/release -p test_macos_update_smoke.py
"""

import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path, PurePosixPath
import plistlib
import random
import tempfile
import unittest
from unittest import mock


SCRIPT = Path(__file__).resolve().with_name("macos_update_smoke.py")
spec = importlib.util.spec_from_file_location("macos_update_smoke", SCRIPT)
smoke = importlib.util.module_from_spec(spec)
spec.loader.exec_module(smoke)

# Đường dẫn và pid giả; không lấy từ máy thật. PurePosixPath giữ dấu "/" như log của macOS: trên
# Windows, Path đổi nó thành dấu gạch ngược và test không còn giống log thật.
WORK = PurePosixPath("/private/var/folders/zz/fake/T/crossdesk-update-smoke-abc123")
TOKEN = "crossdesk-update-smoke-0011aabbccdd"


def event(message, process="/System/Library/Frameworks/Security.framework/Versions/A/MachServices/authd.xpc/"
          "Contents/MacOS/authd"):
    return {"eventMessage": message, "processImagePath": process}


def granted(client, client_pid, creator, creator_pid):
    return event(f"Succeeded authorizing right 'system.privilege.admin' by client '{client}' [{client_pid}] "
                 f"for authorization created by '{creator}' [{creator_pid}] (3,0) (engine 42)")


def evaluates(path, pid):
    return event(f"Process {path} (PID {pid}) evaluates 1 rights with flags 00000003 (engine 42): <private>")


MDM = evaluates("/usr/libexec/mdmclient", 412)
MARKER = event(f"{TOKEN} begin", process="/usr/bin/logger")


class ParseEventsTest(unittest.TestCase):
    def test_skips_banner_and_broken_lines(self):
        lines = ["Filtering the log data using \"subsystem == ...\"", "",
                 json.dumps(MDM), "{not json", json.dumps({"other": 1}), json.dumps([1, 2]), json.dumps(MARKER)]
        self.assertEqual(smoke.parse_events(lines), [MDM, MARKER])


class EventProcessesTest(unittest.TestCase):
    def test_reads_every_form_authd_uses(self):
        message = granted("/usr/libexec/security_authtrampoline", 77, f"{WORK}/update-driver", 76)["eventMessage"]
        self.assertEqual(smoke.event_processes(message),
                         [("/usr/libexec/security_authtrampoline", 77), (f"{WORK}/update-driver", 76)])
        self.assertEqual(smoke.event_processes(MDM["eventMessage"]), [("/usr/libexec/mdmclient", 412)])
        self.assertEqual(smoke.event_processes("Process /Applications/My App.app/Contents/MacOS/My App (PID 9) "
                                               "evaluates 1 rights"),
                         [("/Applications/My App.app/Contents/MacOS/My App", 9)])
        self.assertEqual(smoke.event_processes("no process here"), [])


class AttributedEventsTest(unittest.TestCase):
    def attributed(self, *events, pids=frozenset({4242})):
        return smoke.attributed_events(list(events), [WORK, WORK.parent / "new.pkg"], set(pids), TOKEN)

    def test_background_noise_is_ignored(self):
        self.assertEqual(self.attributed(MDM, granted("/usr/libexec/mdmclient", 412, "/usr/libexec/mdmclient", 412),
                                         MARKER), [])

    def test_marker_is_not_an_authorization(self):
        self.assertEqual(self.attributed(event(f"{TOKEN} end created by '{WORK}/x' [1]",
                                               process="/usr/bin/logger")), [])

    def test_paths_under_the_smoke_fail(self):
        found = self.attributed(granted("/usr/libexec/mdmclient", 412, f"{WORK}/driver-tmp/a/CrossDesk.app/"
                                        "Contents/MacOS/crossdesk_updater", 99))
        self.assertEqual(len(found), 1)
        self.assertIn("belongs to the smoke", found[0])
        self.assertEqual(len(self.attributed(evaluates(str(WORK), 98))), 1)

    def test_sibling_folder_with_the_same_prefix_is_not_the_smoke(self):
        self.assertEqual(self.attributed(evaluates(f"{WORK}-other/tool", 97)), [])

    def test_smoke_process_ids_fail(self):
        found = self.attributed(evaluates("/usr/libexec/somethingd", 4242))
        self.assertEqual(len(found), 1)
        self.assertIn("process 4242 started by the smoke", found[0])

    def test_update_tools_fail(self):
        for tool in ("/usr/bin/osascript", "/usr/libexec/security_authtrampoline", "/usr/sbin/installer",
                     "/usr/bin/ditto", "/usr/sbin/pkgutil", "/usr/bin/codesign"):
            with self.subTest(tool=tool):
                found = self.attributed(evaluates(tool, 31))
                self.assertEqual(len(found), 1)
                self.assertIn("a tool the update path runs", found[0])

    def test_security_agent_mentioning_the_smoke_fails(self):
        prompt = event(f"Showing the password dialog for {WORK}/driver-tmp/x/CrossDesk.app",
                       process="/System/Library/Frameworks/Security.framework/Versions/A/MachServices/"
                               "SecurityAgent.bundle/Contents/MacOS/SecurityAgent")
        found = self.attributed(prompt)
        self.assertEqual(len(found), 1)
        self.assertTrue(found[0].startswith("SecurityAgent: "))
        self.assertIn("SecurityAgent mentions the smoke", found[0])


class DetectorTest(unittest.TestCase):
    def test_main_keeps_the_probe_outside_the_smoke(self):
        seen = {}

        def fake_smoke(args, report, work, detector):
            seen.update(work=work, detector=detector, work_exists=work.is_dir(), detector_exists=detector.is_dir())
            return []

        with mock.patch.object(smoke.sys, "platform", "darwin"), mock.patch.object(smoke, "smoke", fake_smoke), \
                contextlib.redirect_stdout(io.StringIO()):
            smoke.main(["--package", "p.pkg", "--version", "1", "--source", ".", "--previous-app", "a"])
        self.assertTrue(seen["work_exists"] and seen["detector_exists"])
        self.assertNotEqual(seen["work"], seen["detector"])
        self.assertNotIn(seen["work"], seen["detector"].parents)
        self.assertNotIn(seen["detector"], seen["work"].parents)

    def test_probe_counts_for_the_detector_and_not_against_the_smoke(self):
        root = WORK.parent / "crossdesk-update-smoke-def456"
        work, detector = root / "update", root / "detector"
        probe = evaluates(f"{detector}/auth-probe", 555)
        self.assertEqual(len(smoke.attributed_events([probe, MDM, MARKER], [detector], {555}, TOKEN)), 1)
        self.assertEqual(smoke.attributed_events([probe], [work, WORK.parent / "new.pkg"], {4242}, TOKEN), [])

    def test_probe_never_allows_interaction(self):
        self.assertIn("AuthorizationCopyRights", smoke.DETECTOR_SOURCE)
        self.assertNotIn("InteractionAllowed", smoke.DETECTOR_SOURCE)


class ForbiddenImportsTest(unittest.TestCase):
    def test_matches_whole_symbols_only(self):
        nm = "\n".join(["                 U _AuthorizationCreateFromExternalForm", "                 U _SMJobBless",
                        "_xpc_connection_create_mach_service", "                 U _CFRelease", ""])
        self.assertEqual(smoke.forbidden_imports(nm, smoke.PROMPT_IMPORTS), ["_SMJobBless"])
        self.assertEqual(smoke.forbidden_imports(nm, smoke.PROMPT_IMPORTS + smoke.HELPER_IMPORTS),
                         ["_SMJobBless", "_xpc_connection_create_mach_service"])
        self.assertEqual(smoke.forbidden_imports("", smoke.PROMPT_IMPORTS), [])


def release(tag, published, assets=None, **flags):
    """Một release giả theo dạng của REST API; mặc định kèm gói Mac và gói Windows."""
    if assets is None:
        assets = [smoke.mac_asset(tag), f"crossdesk-windows-x64-{tag}.exe"]
    return {"tag_name": tag, "published_at": published, "assets": [{"name": name} for name in assets],
            "draft": False, "prerelease": False, **flags}


class PickPreviousTest(unittest.TestCase):
    RELEASES = [
        release("v9.9.9-1-20991231", "2099-12-31T00:00:00Z"),
        release("v9.9.8-2-20991230", "2099-12-30T00:00:00Z"),
        release("v9.9.8-1-20991201", "2099-12-01T00:00:00Z"),
        release("", "2100-01-01T00:00:00Z"),
    ]

    def test_skips_the_release_being_built(self):
        self.assertEqual(smoke.pick_previous(self.RELEASES, "9.9.9-1-20991231"), "v9.9.8-2-20991230")
        self.assertEqual(smoke.pick_previous(self.RELEASES, "v9.9.9-1-20991231"), "v9.9.8-2-20991230")

    def test_newest_by_publish_time_not_list_order(self):
        shuffled = list(reversed(self.RELEASES))
        self.assertEqual(smoke.pick_previous(shuffled, "1.0.0"), "v9.9.9-1-20991231")

    def test_nothing_to_update_from(self):
        self.assertIsNone(smoke.pick_previous(self.RELEASES[:1], "9.9.9-1-20991231"))
        self.assertIsNone(smoke.pick_previous([], "1.0.0"))

    def test_skips_a_newer_release_without_a_mac_package(self):
        # Một bản chỉ phát hành cho Windows không được chặn smoke của bản Mac kế tiếp.
        windows_only = release("v9.9.9-2-21000101", "2100-01-01T00:00:00Z",
                               assets=["crossdesk-windows-x64-v9.9.9-2-21000101.exe"])
        other_mac_name = release("v9.9.9-3-21000102", "2100-01-02T00:00:00Z",
                                 assets=["crossdesk-macos-arm64-v9.9.9-1-20991231.pkg"])
        releases = [other_mac_name, windows_only, *self.RELEASES]
        self.assertEqual(smoke.pick_previous(releases, "10.0.0"), "v9.9.9-1-20991231")
        self.assertIsNone(smoke.pick_previous([windows_only], "10.0.0"))

    def test_skips_drafts_and_prereleases(self):
        draft = release("v9.9.9-4-21000103", "2100-01-03T00:00:00Z", draft=True)
        prerelease = release("v9.9.9-5-21000104", "2100-01-04T00:00:00Z", prerelease=True)
        self.assertEqual(smoke.pick_previous([draft, prerelease, *self.RELEASES], "10.0.0"), "v9.9.9-1-20991231")

    def test_seeded_releases_always_pick_the_newest_usable_one(self):
        # Ma trận có seed: kết quả luôn là release mới nhất có đủ điều kiện, bất kể thứ tự danh sách.
        rng = random.Random(20261214)
        for _ in range(200):
            releases = []
            for index in range(rng.randint(0, 8)):
                tag = f"v1.{index}.0-1-2099{index + 1:02d}01"
                assets = [smoke.mac_asset(tag)] if rng.random() < 0.6 else [f"crossdesk-linux-x64-{tag}.deb"]
                releases.append(release(tag, f"2099-{index + 1:02d}-01T00:00:00Z", assets=assets,
                                        draft=rng.random() < 0.15, prerelease=rng.random() < 0.15))
            rng.shuffle(releases)
            current = rng.choice([item["tag_name"] for item in releases] or ["v0.0.0"])
            usable = [item for item in releases if item["tag_name"] != current and not item["draft"]
                      and not item["prerelease"] and item["assets"][0]["name"] == smoke.mac_asset(item["tag_name"])]
            expected = max(usable, key=lambda item: item["published_at"])["tag_name"] if usable else None
            self.assertEqual(smoke.pick_previous(releases, current), expected)


class SnapshotTest(unittest.TestCase):
    def test_detects_a_replaced_bundle(self):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "CrossDesk.app"
            self.assertEqual(smoke.snapshot(app), {"exists": False})
            info = app / "Contents" / "Info.plist"
            info.parent.mkdir(parents=True)
            info.write_bytes(plistlib.dumps({"CFBundleShortVersionString": "1.0.0"}))
            before = smoke.snapshot(app)
            self.assertEqual(before["version"], "1.0.0")
            self.assertEqual(smoke.snapshot(app), before)
            info.write_bytes(plistlib.dumps({"CFBundleShortVersionString": "2.0.0"}))
            os.utime(info, ns=(1, 1))
            self.assertNotEqual(smoke.snapshot(app), before)

    def test_broken_info_plist_still_compares(self):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "CrossDesk.app"
            info = app / "Contents" / "Info.plist"
            info.parent.mkdir(parents=True)
            info.write_bytes(b"not a plist")
            self.assertIsNone(smoke.snapshot(app)["version"])


class ReportTest(unittest.TestCase):
    def test_source_without_the_driver_is_reported_skipped(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            report_path = root / "gate" / "macos-update-smoke.json"
            argv = ["--package", str(root / "new.pkg"), "--version", "v9.9.9", "--source", str(root),
                    "--previous-app", str(root / "Old.app"), "--report", str(report_path)]
            stdout, stderr = io.StringIO(), io.StringIO()
            with mock.patch.object(smoke.sys, "platform", "darwin"), \
                    contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
                code = smoke.main(argv)
            self.assertEqual(code, 1)
            report = json.loads(report_path.read_text(encoding="utf-8"))
            self.assertEqual(report["format"], 1)
            self.assertFalse(report["ok"])
            self.assertTrue(report["skipped"])
            self.assertEqual(report["version"], "9.9.9")
            self.assertIn("predates the user-level update path", report["error"])
            self.assertIn("macos-update-smoke: SKIPPED", stdout.getvalue())

    def test_refuses_other_platforms(self):
        with mock.patch.object(smoke.sys, "platform", "linux"), contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit):
                smoke.main(["--package", "p", "--version", "1", "--source", "."])

    def test_arguments_name_one_previous_release(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            smoke.main(["--package", "p", "--version", "1", "--source", ".", "--previous-app", "a",
                        "--previous-tag", "v1"])


if __name__ == "__main__":
    unittest.main()
