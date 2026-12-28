"""Test của smoke phát hành (release_smoke.py) và cổng tĩnh của nó (release_smoke_gates.py).

Không khởi động CrossDesk: lượt chạy thật là cổng release-smoke (cần --gui-binary) và script phát hành.
Ở đây kiểm những điều lượt chạy thật không tự chứng minh được: báo cáo và dòng in ra không lộ IP hay
chuỗi bí mật, hồ sơ kiểm thử đúng quyền, script dừng khi app thoát sớm hoặc giành focus, kiểm tường lửa
Windows chỉ xoá đúng rule mới và không bao giờ thêm rule, tín hiệu dừng vẫn để phần dọn dẹp chạy, lỗi
bất kỳ vẫn thành báo cáo trượt, app crash hay treo sau báo cáo "passed" vẫn làm lượt chạy trượt,
--work-root có sẵn nội dung không bị xoá, và cổng tĩnh bắt từng chốt bị gỡ.
"""

import contextlib
import io
import json
import os
import re
import shutil
import signal
import socket
import stat
import sys
import tempfile
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import release_smoke as smoke  # noqa: E402
import release_smoke_gates as smoke_gates  # noqa: E402
import vietnamese_typing  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
# Giá trị giả theo RFC 5737 và chuỗi ngẫu nhiên giả: không có IP hay mật khẩu thật nào trong test.
FAKE_ADDRESS = "192.0.2.44"
FAKE_PASSWORD = "Xq7Lp2"
FAKE_TOKENS = ("tokenToHostAAAAAAAAAAAAAA", "tokenToControllerBBBBBBBB")
POSIX_ONLY = unittest.skipIf(os.name == "nt", "needs POSIX modes and signals; os.kill on Windows kills")
SMOKE_PLATFORM = unittest.skipUnless(sys.platform in smoke.PLATFORM_NAMES, "the smoke runs on macOS and Windows")


@contextlib.contextmanager
def saved_signal_handlers():
    """main() và stop_on_signals() đổi handler của cả tiến trình test; trả lại như cũ sau mỗi ca."""
    numbers = [getattr(signal, name) for name in smoke.STOP_SIGNALS if hasattr(signal, name)]
    saved = {number: signal.getsignal(number) for number in numbers}
    try:
        yield
    finally:
        for number, handler in saved.items():
            signal.signal(number, handler)


TYPING_SEED = 7


def correct_typing_log(profile):
    """Nhật ký gõ mà một host đúng ghi vào hồ sơ của nó cho vết mang TYPING_SEED."""
    steps = vietnamese_typing.trace_steps(vietnamese_typing.scenarios(TYPING_SEED))
    events = vietnamese_typing.expected_log(steps, sys.platform == "win32")
    (profile / vietnamese_typing.LOG_FILE).write_text(
        "".join(vietnamese_typing.step_line(event) + "\n" for event in events), encoding="utf-8")


def passing_reports():
    """Báo cáo app của một lượt đạt, kèm các khoá bí mật mà báo cáo phát hành không được chép sang."""
    secret = {"address": FAKE_ADDRESS, "password": FAKE_PASSWORD, "clipboard_to_host": FAKE_TOKENS[0],
              "clipboard_to_controller": FAKE_TOKENS[1]}
    return {
        "host": {"role": "host", "state": "passed", "listening": True, "connected": True, "input_events": 10,
                 "input_ok": True, "typing_events": 1300, "typing_ok": True, "clipboard_sent": 2,
                 "clipboard_ok": True, "recover_ok": True, "restore_ok": True, **secret},
        "controller": {"role": "controller", "state": "passed", "connected": True, "frames": 60,
                       "frame_width": 1280, "frame_height": 720, "frames_ok": True, "resized_width": 640,
                       "resized_height": 360, "resize_ok": True, "switch_ok": True, "follow_ok": True,
                       "match_ok": True, "input_rounds": 2, "typing_steps": 1900,
                       "clipboard_sent": 1, "clipboard_ok": True, **secret},
    }


class ConfigAndProfileTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name)

    def tearDown(self):
        self.directory.cleanup()

    def test_config_is_one_key_per_line(self):
        text = smoke.config_text("host", FAKE_ADDRESS, 40123, FAKE_PASSWORD, FAKE_TOKENS, 60, 90)
        values = dict(line.split("=", 1) for line in text.splitlines())
        self.assertTrue(text.endswith("\n"))
        self.assertEqual(values["role"], "host")
        self.assertEqual(values["clipboard_to_host"], FAKE_TOKENS[0])
        self.assertEqual(values["clipboard_to_controller"], FAKE_TOKENS[1])
        self.assertEqual((values["width"], values["height"], values["min_frames"]), ("1280", "720", "60"))

    def test_clipboard_tokens_are_random_and_never_prefixes(self):
        seen = set()
        for _ in range(200):
            to_host, to_controller = smoke.clipboard_tokens()
            for token in (to_host, to_controller):
                self.assertRegex(token, r"^[A-Za-z0-9]{24}$")
            self.assertFalse(to_host.startswith(to_controller) or to_controller.startswith(to_host))
            seen.add(to_host)
        self.assertEqual(len(seen), 200)

    @POSIX_ONLY
    def test_profile_is_private_and_points_away_from_the_network(self):
        profile = smoke.make_profile(self.root / "host-profile", "role=host\n")
        self.assertEqual(stat.S_IMODE(profile.stat().st_mode), 0o700)
        self.assertEqual(stat.S_IMODE((profile / smoke.CONFIG_FILE).stat().st_mode), 0o600)
        settings = (profile / "cache" / "config.ini").read_text(encoding="utf-8")
        for line in ("signal_server_host = 127.0.0.1", "signal_server_port = 9", "enable_daemon = false",
                     "enable_autostart = false", "enable_ip_direct = true"):
            self.assertIn(line, settings.splitlines())

    def test_existing_profile_is_never_reused(self):
        smoke.make_profile(self.root / "host-profile", "role=host\n")
        with self.assertRaises(FileExistsError):
            smoke.make_profile(self.root / "host-profile", "role=host\n")


    def test_host_profile_starts_with_the_display_of_a_killed_run(self):
        profile = smoke.make_profile(self.root / "host-profile", "role=host\n")
        smoke.leave_changed_display(profile)
        record = json.loads((profile / "cache" / smoke.CHANGED_DISPLAYS_FILE).read_text(encoding="utf-8"))
        self.assertEqual(record, {"version": 1, "displays": {"synthetic-1": {
            "original": [1280, 720], "applied": [1024, 720], "screen": [0, 0, 0, 0]}}})
        old = json.loads((profile / "cache" / smoke.OLD_CHANGED_DISPLAYS_FILE).read_text(encoding="utf-8"))
        self.assertEqual(old, {"version": 1, "changed_to": [[[1024, 720]]],
                               "displays": [{"display_key": "synthetic-1", "width": 1280, "height": 720}]})
        self.assertIn("still lists 1 changed display", smoke.unrestored_displays(profile))

    @unittest.skipUnless(sys.platform == "win32", "file owners and ACLs of Windows")
    def test_record_of_a_killed_run_has_the_owner_and_acl_the_app_accepts(self):
        # Chủ sở hữu mặc định của tệp mới tuỳ nơi gọi script (PowerShell hay Git Bash): phải được đặt rõ.
        # PowerShell đóng chuỗi ở cả nháy thẳng lẫn nháy cong, và Windows cho phép cả hai trong tên thư mục.
        profile = smoke.make_profile(self.root / "host's \u2018first\u2019 profile", "role=host\n")
        smoke.leave_changed_display(profile)
        path = smoke.powershell_quoted(profile / "cache" / smoke.CHANGED_DISPLAYS_FILE)
        result = smoke.powershell("[System.Security.Principal.WindowsIdentity]::GetCurrent().User.Value; "
                                  f"[System.IO.File]::GetAccessControl({path})"
                                  ".GetSecurityDescriptorSddlForm('Owner, Access')")
        self.assertEqual(result.returncode, 0, result.stderr)
        user, descriptor = result.stdout.split()
        # Windows thêm cờ AI (đã tính kế thừa) khi đặt DACL; app chỉ xét chủ sở hữu, cờ P và các mục quyền.
        self.assertIn(descriptor, [f"O:{user}D:{flags}(A;;FA;;;{user})" for flags in ("P", "PAI")])

    def test_powershell_quoting_doubles_every_mark_that_ends_a_string(self):
        for mark in "'\u2018\u2019\u201a\u201b":
            with self.subTest(mark=f"U+{ord(mark):04X}"):
                self.assertEqual(smoke.powershell_quoted(f"C:/a{mark}b"), f"'C:/a{mark}{mark}b'")
        self.assertEqual(smoke.powershell_quoted(Path("plain")), "'plain'")

    def test_windows_record_that_cannot_be_made_private_stops_the_run(self):
        profile = smoke.make_profile(self.root / "host-profile", "role=host\n")
        answer = SimpleNamespace(returncode=1, stdout="", stderr="access denied")
        with mock.patch.object(smoke.sys, "platform", "win32"), \
                mock.patch.object(smoke, "powershell", return_value=answer) as called, \
                self.assertRaisesRegex(smoke.SmokeFailure, "cannot make the record .* private: access denied"):
            smoke.leave_changed_display(profile)
        self.assertIn(smoke.CHANGED_DISPLAYS_FILE, called.call_args.args[0])

    def test_only_a_removed_or_empty_record_means_the_display_was_restored(self):
        profile = smoke.make_profile(self.root / "host-profile", "role=host\n")
        path = profile / "cache" / smoke.CHANGED_DISPLAYS_FILE
        self.assertIsNone(smoke.unrestored_displays(profile))
        for text in ("", "[]", "{}", '{"displays": 3}'):
            path.write_text(text, encoding="utf-8")
            with self.subTest(text=text):
                self.assertIn("unreadable", smoke.unrestored_displays(profile))
        path.write_text('{"version": 1, "displays": {}}', encoding="utf-8")
        self.assertIsNone(smoke.unrestored_displays(profile))

    def test_a_host_before_1_7_14_empties_its_own_record_only(self):
        profile = smoke.make_profile(self.root / "host-profile", "role=host\n")
        smoke.leave_changed_display(profile)
        (profile / "cache" / smoke.OLD_CHANGED_DISPLAYS_FILE).write_text(
            '{"version": 1, "displays": [], "changed_to": []}', encoding="utf-8")
        self.assertIsNone(smoke.unrestored_displays(profile))


class ScrubAndReportTest(unittest.TestCase):
    def test_scrub_hides_known_secrets_and_any_ipv4(self):
        line = f"controller: failed connect to {FAKE_ADDRESS} with {FAKE_PASSWORD}, saw 10.20.30.40"
        self.assertEqual(smoke.scrub(line, (FAKE_ADDRESS, FAKE_PASSWORD, "")),
                         "controller: failed connect to <hidden> with <hidden>, saw <ip>")

    def test_scrub_keeps_versions_and_counts(self):
        line = "1.7.12-3-20261214: 60 frames at 1280x720"
        self.assertEqual(smoke.scrub(line, ("",)), line)

    def test_release_report_copies_only_counts_and_flags(self):
        reports = passing_reports()
        report = smoke.build_report("9.9.9-1-20991231", 60, reports, [], True)
        text = json.dumps(report)
        for secret in (FAKE_ADDRESS, FAKE_PASSWORD, *FAKE_TOKENS):
            self.assertNotIn(secret, text)
        self.assertEqual(set(report["host"]), set(smoke.REPORT_KEYS))
        self.assertEqual((report["ok"], report["frames"], report["input_ok"], report["typing_ok"],
                          report["clipboard_to_host_ok"], report["clipboard_round_trip_ok"], report["resize_ok"],
                          report["switch_ok"], report["follow_ok"], report["match_ok"],
                          report["recover_ok"], report["restore_ok"]),
                         (True, 60, True, True, True, True, True, True, True, True, True, True))
        for role in smoke.ROLES:
            self.assertNotRegex(smoke.describe(reports[role]), "|".join([re.escape(FAKE_ADDRESS), *FAKE_TOKENS]))

    def test_report_is_written_whole(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "gate" / "release-smoke" / "macos.json"
            smoke.write_report(path, {"format": 1})
            self.assertEqual(json.loads(path.read_text(encoding="utf-8")), {"format": 1})
            self.assertEqual([entry.name for entry in path.parent.iterdir()], ["macos.json"])

    def test_app_bundle_is_found_only_for_a_bundle_binary(self):
        root = Path(tempfile.gettempdir())
        self.assertEqual(smoke.app_bundle(root / "CrossDesk.app" / "Contents" / "MacOS" / "CrossDesk"),
                         root / "CrossDesk.app")
        self.assertIsNone(smoke.app_bundle(root / "build" / "release" / "crossdesk"))
        self.assertIsNone(smoke.app_bundle(root / "CrossDesk" / "Contents" / "MacOS" / "CrossDesk"))


class FakeInstance:
    def __init__(self, report=None, status=None, pid=4242):
        self.current = report
        self.status = status
        self.process = SimpleNamespace(pid=pid)

    def report(self):
        return self.current

    def exit_status(self):
        return self.status


class WaitForTest(unittest.TestCase):
    def setUp(self):
        patcher = mock.patch.object(smoke, "POLL_SECONDS", 0.01)
        patcher.start()
        self.addCleanup(patcher.stop)

    def instances(self, **values):
        return {"host": FakeInstance(**values)}

    def test_returns_as_soon_as_the_predicate_holds(self):
        instances = self.instances(report={"state": "passed"})
        reports = smoke.wait_for(instances, lambda found: found["host"]["state"] == "passed", 5, None)
        self.assertEqual(reports, {"host": {"state": "passed"}})

    def test_instance_that_exits_early_stops_the_run(self):
        instances = self.instances(report={"state": "running", "listening": True}, status="exit code 3")
        with self.assertRaisesRegex(smoke.SmokeFailure, r"host exited before finishing \(exit code 3\)"):
            smoke.wait_for(instances, lambda found: False, 5, None)

    def test_instance_that_finished_and_exited_is_fine(self):
        instances = self.instances(report={"state": "failed"}, status="exit code 1")
        self.assertEqual(smoke.wait_for(instances, lambda found: False, 0, None), {"host": {"state": "failed"}})

    def test_test_instance_in_front_is_focus_theft(self):
        instances = self.instances(report={"state": "running"})
        with mock.patch.object(smoke, "frontmost_pid", return_value=4242):
            with self.assertRaisesRegex(smoke.SmokeFailure, "focus stolen"):
                smoke.wait_for(instances, lambda found: False, 5, lambda: {4242})
        with mock.patch.object(smoke, "frontmost_pid", return_value=7):
            self.assertEqual(smoke.wait_for(instances, lambda found: False, 0, lambda: {4242}),
                             {"host": {"state": "running"}})

    def test_records_when_each_final_report_first_appeared(self):
        instances = {"host": FakeInstance(report={"state": "running"}),
                     "controller": FakeInstance(report={"state": "passed"})}
        reported_at = {}
        before = time.monotonic()
        smoke.wait_for(instances, lambda found: False, 0.05, None, reported_at)
        self.assertEqual(set(reported_at), {"controller"})
        first = reported_at["controller"]
        self.assertTrue(before <= first <= time.monotonic())
        instances["host"].current = {"state": "failed"}
        smoke.wait_for(instances, lambda found: True, 5, None, reported_at)
        self.assertEqual(reported_at["controller"], first, "a later poll moved the first sighting")
        self.assertGreater(reported_at["host"], first)

    def test_records_when_each_app_was_last_seen_running(self):
        instances = {"host": FakeInstance(report={"state": "running"}),
                     "controller": FakeInstance(report={"state": "passed"})}
        alive_at = {}
        before = time.monotonic()
        smoke.wait_for(instances, lambda found: False, 0.05, None, {}, alive_at)
        self.assertEqual(set(alive_at), {"host", "controller"})
        last = alive_at["controller"]
        self.assertTrue(before <= last <= time.monotonic())
        instances["controller"].status = "exit code 0"
        smoke.wait_for(instances, lambda found: False, 0.05, None, {}, alive_at)
        self.assertEqual(alive_at["controller"], last, "an app that had exited was recorded as running")
        self.assertGreater(alive_at["host"], last)


class ExitingInstance(FakeInstance):
    """Bản giả còn chạy thêm vài lần hỏi rồi mới có trạng thái thoát cuối."""

    def __init__(self, final_status, polls_before_exit=0, report=None):
        super().__init__(report=report)
        self.final_status = final_status
        self.polls = polls_before_exit
        self.stopped = False

    def exit_status(self):
        if self.polls > 0:
            self.polls -= 1
            return None
        return self.final_status

    def stop(self):
        self.stopped = True

    def keep_logs(self):
        pass

    def fatal_lines(self):
        return []


class TimedInstance(ExitingInstance):
    """Bản giả theo đồng hồ: báo cáo cuối hiện ra sau report_after giây, app thoát sau exit_after giây."""

    def __init__(self, final_status, report, report_after, exit_after):
        super().__init__(final_status, report=report)
        self.start = time.monotonic()
        self.report_after = report_after
        self.exit_after = exit_after

    def report(self):
        if time.monotonic() - self.start < self.report_after:
            return {**self.current, "state": "running"}
        return self.current

    def exit_status(self):
        return self.final_status if time.monotonic() - self.start >= self.exit_after else None


class FakeClock:
    """Đồng hồ giả thay module time của release_smoke: sleep chỉ đẩy giờ lên."""

    def __init__(self, now):
        self.now = now

    def monotonic(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds


class ClockInstance(ExitingInstance):
    """Bản giả theo đồng hồ giả: còn chạy tới exit_time rồi thoát với mã 0."""

    def __init__(self, clock, exit_time):
        super().__init__("exit code 0")
        self.clock = clock
        self.exit_time = exit_time

    def exit_status(self):
        return self.final_status if self.clock.now >= self.exit_time else None


class AwaitExitsTest(unittest.TestCase):
    def setUp(self):
        patcher = mock.patch.object(smoke, "POLL_SECONDS", 0.01)
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_clean_exit_within_the_grace_is_fine(self):
        instances = {"host": ExitingInstance("exit code 0", polls_before_exit=3),
                     "controller": ExitingInstance("exit code 0")}
        self.assertEqual(smoke.await_exits(instances, 5), [])

    def test_crash_kill_or_hang_after_the_final_report_fails(self):
        instances = {"host": ExitingInstance("killed by signal 11"), "controller": ExitingInstance("exit code 3")}
        self.assertEqual(smoke.await_exits(instances, 5), ["host: killed by signal 11 after its final report",
                                                          "controller: exit code 3 after its final report"])
        hung = {"host": ExitingInstance("exit code 0", polls_before_exit=10 ** 6)}
        self.assertEqual(smoke.await_exits(hung, 0.05), ["host: still running 0.05s after its final report"])

    def test_each_app_gets_the_grace_from_its_own_report(self):
        # Bên điều khiển báo xong 0,5 giây trước host. Nó thoát lúc 0,75 giây: quá hạn của chính nó
        # (0,5) nhưng còn trong hạn tính từ báo cáo của host (1,0), nên tính chung thì lọt.
        now = time.monotonic()
        instances = {"host": TimedInstance("exit code 0", {}, 0, 0.1),
                     "controller": TimedInstance("exit code 0", {}, 0, 0.75)}
        self.assertEqual(smoke.await_exits(instances, 1.0, {"host": now, "controller": now - 0.5}),
                         ["controller: still running 1.0s after its final report"])
        now = time.monotonic()
        instances = {"host": TimedInstance("exit code 0", {}, 0, 0.1),
                     "controller": TimedInstance("exit code 0", {}, 0, 0.2)}
        self.assertEqual(smoke.await_exits(instances, 1.0, {"host": now, "controller": now - 0.5}), [])

    def test_app_seen_running_past_its_grace_fails_even_if_it_exited_since(self):
        # Bên điều khiển đã thoát với mã 0 trước khi bước kiểm thoát bắt đầu, nhưng lúc chờ host thì còn
        # thấy nó chạy 1,5 giây sau báo cáo của nó, tức quá hạn 1 giây.
        now = time.monotonic()
        instances = {"host": ExitingInstance("exit code 0"), "controller": ExitingInstance("exit code 0")}
        reported = {"host": now, "controller": now - 2.0}
        self.assertEqual(smoke.await_exits(instances, 1.0, reported, {"controller": now - 0.5}),
                         ["controller: still running 1.0s after its final report"])
        self.assertEqual(smoke.await_exits(instances, 1.0, reported, {"controller": now - 1.5}), [])

    def test_exit_between_the_last_poll_and_the_deadline_is_in_time(self):
        # Đồng hồ giả, hỏi mỗi 0,4 giây: các lần hỏi rơi vào 114,8 và 115,2, hạn là 115,0. App thoát lúc
        # 114,9 là kịp hạn, dù lần đầu thấy nó đã thoát là sau hạn; app thoát lúc 115,3 thì không.
        clock = FakeClock(100.0)
        with mock.patch.object(smoke, "time", clock), mock.patch.object(smoke, "POLL_SECONDS", 0.4):
            for exit_time, expected in ((114.9, []), (115.3, ["controller: still running 15s after its final report"])):
                clock.now = 100.0
                instances = {"controller": ClockInstance(clock, exit_time)}
                with self.subTest(exit_time=exit_time):
                    self.assertEqual(smoke.await_exits(instances, 15, {"controller": 100.0}), expected)


class RunTest(unittest.TestCase):
    """run() với app giả: cả hai báo "passed", chỉ cách app thoát là khác nhau."""

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        for name, value in (("POLL_SECONDS", 0.01), ("EXIT_GRACE", 0.2), ("lan_address", lambda: FAKE_ADDRESS),
                            ("free_port", lambda: 40000), ("frontmost_pid", lambda: None)):
            patcher = mock.patch.object(smoke, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)
        seed = mock.patch.object(vietnamese_typing, "new_seed", lambda: TYPING_SEED)
        seed.start()
        self.addCleanup(seed.stop)

    def keep(self, created, role, profile, fake, restores=True):
        """Ghi lại bản giả. App host thật xoá bản ghi màn hình đã đổi trước khi báo đạt; bản giả cũng vậy."""
        created[role] = fake
        fake.profile = profile
        if role == "host" and restores:
            (profile / "cache" / smoke.CHANGED_DISPLAYS_FILE).unlink()
        return fake

    def run_with(self, statuses, input_frame_version=None, skipped=(), typing_log=correct_typing_log, unaware=(),
                 restores=True, **options):
        """unaware: các vai là bản cũ, báo cáo không có khoá nào của vết gõ."""
        created = {}
        self.binaries = {}
        self.reports = reports = passing_reports()
        for role in unaware:
            for key in ("typing_events", "typing_steps", "typing_ok"):
                reports[role].pop(key, None)
        for role, step in skipped:
            reports[role][step] = False
        if input_frame_version is not None:
            reports["controller"]["input_frame_version"] = input_frame_version

        def instance(role, binary, profile, *_):
            self.binaries[role] = Path(binary).name
            if role == "host":
                typing_log(profile)
            else:
                self.trace_given = (profile / vietnamese_typing.TRACE_FILE).is_file()
            return self.keep(created, role, profile, ExitingInstance(statuses[role], report=reports[role]), restores)

        work = Path(tempfile.mkdtemp(dir=self.root))
        with mock.patch.object(smoke, "Instance", side_effect=instance):
            _, problems = smoke.run(self.root / "crossdesk", work, self.root / "out", 60, 90, **options)
        self.assertTrue(all(fake.stopped for fake in created.values()), "an instance was left running")
        return problems

    def test_same_build_must_send_input_as_frames(self):
        clean = {"host": "exit code 0", "controller": "exit code 0"}
        self.assertEqual(self.run_with(clean, input_frame_version=1), [])
        self.assertEqual(self.run_with(clean, input_frame_version=0),
                         ["controller: sent mouse and keyboard as JSON to a host of the same build"])
        # Host là bản khác: JSON là cách đúng khi bản đó không quảng bá khung.
        self.assertEqual(self.run_with(clean, input_frame_version=0, host_binary=self.root / "older"), [])
        self.assertEqual(self.binaries, {"host": "older", "controller": "crossdesk"})

    def test_same_build_must_run_every_step(self):
        clean = {"host": "exit code 0", "controller": "exit code 0"}
        for role, steps in smoke.SKIPPABLE_STEPS.items():
            for step in steps:
                with self.subTest(role=role, step=step):
                    self.assertEqual(self.run_with(clean, skipped=[(role, step)]),
                                     [f"{role}: passed without the {step} step against the same build"])
                    self.assertEqual(
                        self.run_with(clean, skipped=[(role, step)], host_binary=self.root / "older"), [])

    def test_typed_text_that_arrives_damaged_or_not_at_all_fails(self):
        clean = {"host": "exit code 0", "controller": "exit code 0"}

        def damaged_log(profile):
            correct_typing_log(profile)
            path = profile / vietnamese_typing.LOG_FILE
            path.write_text(path.read_text(encoding="utf-8").rsplit("text", 1)[0], encoding="utf-8")

        def no_log(_):
            pass

        self.assertTrue(self.run_with(clean, typing_log=damaged_log))
        self.assertEqual(self.run_with(clean, typing_log=no_log),
                         [f"typing: the host wrote no typing log (CROSSDESK_TYPING_SEED={TYPING_SEED})"])

    def test_typing_is_judged_only_when_both_builds_know_the_trace(self):
        clean = {"host": "exit code 0", "controller": "exit code 0"}

        def no_log(_):
            pass

        def host_log_without_trace(profile):
            (profile / vietnamese_typing.LOG_FILE).write_text("key 65 1\n", encoding="utf-8")

        # (vai là bản cũ, nhật ký của host, có đặt vết không, typing_ok): vết làm đầy nhật ký input của host
        # cũ, còn controller cũ không phát vết nên nhật ký của host mới chỉ có các phím của vòng input.
        older = {"host_binary": self.root / "older"}
        for unaware, log, trace, verdict in (((), correct_typing_log, True, True),
                                             (("host",), no_log, False, None),
                                             (("controller",), host_log_without_trace, True, None)):
            with self.subTest(unaware=unaware):
                self.assertEqual(self.run_with(clean, typing_log=log, unaware=unaware, **older), [])
                self.assertEqual((self.trace_given, self.reports["host"]["typing_ok"]), (trace, verdict))
        # Hai bản đều biết vết thì mất nhật ký là trượt, dù là hai bản khác nhau; cùng một bản mà báo cáo
        # thiếu khoá cũng không được bỏ qua việc chấm.
        missing = [f"typing: the host wrote no typing log (CROSSDESK_TYPING_SEED={TYPING_SEED})"]
        self.assertEqual(self.run_with(clean, typing_log=no_log, **older), missing)
        self.assertEqual(self.run_with(clean, typing_log=no_log, unaware=("host", "controller")), missing)

    def test_clean_exits_pass(self):
        self.assertEqual(self.run_with({"host": "exit code 0", "controller": "exit code 0"}), [])

    def test_host_that_passes_but_still_records_a_changed_display_fails(self):
        self.assertEqual(self.run_with({"host": "exit code 0", "controller": "exit code 0"}, restores=False),
                         ["host: the record still lists 1 changed display(s) after the session"])

    def test_passed_report_followed_by_a_crash_fails(self):
        self.assertEqual(self.run_with({"host": "exit code 0", "controller": "killed by signal 11"}),
                         ["controller: killed by signal 11 after its final report"])
        self.assertEqual(self.run_with({"host": "exit code 2", "controller": "exit code 0"}),
                         ["host: exit code 2 after its final report"])

    def test_passed_report_followed_by_a_hang_fails(self):
        self.assertEqual(self.run_with({"host": None, "controller": "exit code 0"}),
                         ["host: still running 0.2s after its final report"])

    def test_app_that_reports_first_must_exit_within_its_own_grace(self):
        # Host báo xong lúc 0,8 giây, bên điều khiển ngay từ đầu nhưng 1,5 giây mới thoát: quá 1 giây
        # của chính nó, dù vẫn trong 1 giây tính từ báo cáo của host.
        created = {}
        reports = passing_reports()
        timing = {"host": (0.8, 0.9), "controller": (0, 1.5)}

        def instance(role, _binary, profile, *_):
            if role == "host":
                correct_typing_log(profile)
            return self.keep(created, role, profile, TimedInstance("exit code 0", reports[role], *timing[role]))

        work = Path(tempfile.mkdtemp(dir=self.root))
        with mock.patch.object(smoke, "EXIT_GRACE", 1.0), mock.patch.object(smoke, "Instance", side_effect=instance):
            _, problems = smoke.run(self.root / "crossdesk", work, self.root / "out", 60, 90)
        self.assertEqual(problems, ["controller: still running 1.0s after its final report"])
        self.assertTrue(all(fake.stopped for fake in created.values()), "an instance was left running")

    def test_app_that_exits_late_while_the_other_still_works_fails(self):
        # Bên điều khiển báo xong ngay, thoát lúc 0,5 giây (quá hạn 0,3 của nó) nhưng trước khi host báo
        # xong lúc 0,8 giây. Lúc bước kiểm thoát bắt đầu thì nó đã thoát với mã 0, nên chỉ thời điểm thấy
        # nó thoát mới lộ ra việc quá hạn.
        created = {}
        reports = passing_reports()
        timing = {"host": (0.8, 0.85), "controller": (0, 0.5)}

        def instance(role, _binary, profile, *_):
            if role == "host":
                correct_typing_log(profile)
            return self.keep(created, role, profile, TimedInstance("exit code 0", reports[role], *timing[role]))

        work = Path(tempfile.mkdtemp(dir=self.root))
        with mock.patch.object(smoke, "EXIT_GRACE", 0.3), mock.patch.object(smoke, "Instance", side_effect=instance):
            _, problems = smoke.run(self.root / "crossdesk", work, self.root / "out", 60, 90)
        self.assertEqual(problems, ["controller: still running 0.3s after its final report"])


class FakePowerShell:
    """PowerShell giả: hai ảnh chụp tường lửa liên tiếp, ghi lại mọi lệnh khác."""

    def __init__(self, before, after, fail_remove=False):
        self.snapshots = [before, after]
        self.commands = []
        self.fail_remove = fail_remove

    def __call__(self, script, timeout=180):
        if "Get-NetFirewallApplicationFilter" in script:
            self.scripts = getattr(self, "scripts", []) + [script]
            return SimpleNamespace(returncode=0, stdout=json.dumps(self.snapshots.pop(0)), stderr="")
        self.commands.append(script)
        return SimpleNamespace(returncode=1 if self.fail_remove else 0, stdout="", stderr="")


def rule(name):
    return {"name": name, "direction": "Inbound", "action": "Allow"}


class WindowsFirewallTest(unittest.TestCase):
    BINARY = r"C:\build\it's\crossdesk.exe"

    def changes(self, fake):
        with mock.patch.object(smoke, "powershell", fake):
            before = smoke.windows_firewall_snapshot(self.BINARY)
            return smoke.windows_firewall_changes(self.BINARY, before)

    def test_unchanged_firewall_has_no_problems(self):
        state = {"rules": [rule("old")], "dialogs": [11], "profiles": []}
        fake = FakePowerShell(state, state)
        self.assertEqual(self.changes(fake), [])
        self.assertEqual(fake.commands, [])
        # Đường dẫn exe đi vào chuỗi PowerShell trong nháy đơn, nên nháy đơn phải được nhân đôi.
        self.assertIn(r"GetFullPath('C:\build\it''s\crossdesk.exe')", fake.scripts[0])

    def test_only_the_new_rule_is_removed_and_reported(self):
        before = {"rules": rule("old"), "dialogs": [], "profiles": []}
        after = {"rules": [rule("old"), rule("new 'one'")], "dialogs": [77], "profiles": []}
        fake = FakePowerShell(before, after)
        self.assertEqual(self.changes(fake), [
            "Windows created a firewall rule for the test exe (Inbound Allow); removed",
            "1 firewall prompt process(es) appeared during the run",
        ])
        self.assertEqual(fake.commands, ["Remove-NetFirewallRule -Name 'new ''one'''"])

    def test_rule_that_cannot_be_removed_is_still_reported(self):
        fake = FakePowerShell({"rules": [], "dialogs": [], "profiles": []},
                              {"rules": [rule("new")], "dialogs": [], "profiles": []}, fail_remove=True)
        self.assertEqual(self.changes(fake), [
            "Windows created a firewall rule for the test exe (Inbound Allow); could not remove it"])

    def test_unreadable_firewall_fails_the_run(self):
        failing = mock.Mock(return_value=SimpleNamespace(returncode=1, stdout="", stderr="access denied"))
        with mock.patch.object(smoke, "powershell", failing):
            with self.assertRaisesRegex(smoke.SmokeFailure, "cannot read the Windows firewall rules"):
                smoke.windows_firewall_snapshot(self.BINARY)

    def test_dialog_probe_skips_its_own_process(self):
        # Dòng lệnh của chính PowerShell này chứa mẫu tìm hộp thoại; thiếu điều kiện $PID là dương tính giả.
        self.assertIn("$_.ProcessId -ne $PID", smoke.WINDOWS_FIREWALL_SCRIPT)

    def test_script_never_adds_or_changes_firewall_rules(self):
        source = (REPO / "scripts" / "verify" / "release_smoke.py").read_text(encoding="utf-8")
        self.assertNotRegex(source, r"(?i)New-NetFirewallRule|Set-NetFirewall|Disable-NetFirewall|netsh")


@POSIX_ONLY
class StopSignalsTest(unittest.TestCase):
    def test_every_stop_signal_becomes_smoke_stopped(self):
        # SIGALRM là hạn giờ cứng của build_macos.sh, SIGHUP là ssh rớt, SIGTERM là cổng verify quá giờ.
        for name in ("SIGTERM", "SIGALRM", "SIGHUP"):
            with self.subTest(signal=name), saved_signal_handlers():
                smoke.stop_on_signals()
                with self.assertRaisesRegex(smoke.SmokeStopped, f"stopped by {name}"):
                    os.kill(os.getpid(), getattr(signal, name))
                    for _ in range(200):
                        time.sleep(0.01)
                # Tín hiệu lặp lại bị bỏ qua để không cắt ngang việc dọn dẹp.
                self.assertEqual(signal.getsignal(signal.SIGTERM), signal.SIG_IGN)


class AllPorts:
    def __contains__(self, port):
        return True


def fake_socket(held, bound):
    """socket.socket giả: bind ghi lại (kiểu, endpoint) và lỗi khi cổng nằm trong held[kiểu]."""

    class FakeSocket:
        def __init__(self, family, kind):
            self.kind = kind

        def __enter__(self):
            return self

        def __exit__(self, *details):
            return False

        def bind(self, endpoint):
            bound.append((self.kind, endpoint))
            if endpoint[1] in held.get(self.kind, ()):
                raise OSError(10013, "port held by another protocol user")

    return FakeSocket


class FreePortTest(unittest.TestCase):
    def free_port(self, held, candidates=None):
        bound = []
        with mock.patch.object(smoke.socket, "socket", fake_socket(held, bound)):
            try:
                return smoke.free_port(candidates), bound
            except smoke.SmokeFailure:
                return None, bound

    def test_port_held_for_either_protocol_is_skipped(self):
        held = {socket.SOCK_DGRAM: {30001}, socket.SOCK_STREAM: {30002}}
        port, bound = self.free_port(held, [30001, 30002, 30003])
        self.assertEqual(port, 30003)
        # Kiểm trên 0.0.0.0: cổng mà dịch vụ khác giữ trên địa chỉ wildcard không được coi là trống.
        self.assertEqual({endpoint[0] for _, endpoint in bound}, {"0.0.0.0"})
        self.assertIn((socket.SOCK_DGRAM, ("0.0.0.0", 30003)), bound)

    def test_candidates_are_spread_below_the_ephemeral_range(self):
        # Windows giữ từng khối vài trăm cổng UDP cho Hyper-V và WSL; dãy cổng liền nhau có thể rơi trọn vào đó.
        port, bound = self.free_port({socket.SOCK_STREAM: AllPorts()})
        self.assertIsNone(port)
        tried = [endpoint[1] for kind, endpoint in bound if kind == socket.SOCK_STREAM]
        self.assertEqual(len(set(tried)), smoke.PORT_TRIES)
        self.assertTrue(all(smoke.PORT_RANGE[0] <= value < smoke.PORT_RANGE[1] for value in tried))
        self.assertLessEqual(smoke.PORT_RANGE[1], 49152)
        self.assertGreater(max(tried) - min(tried), 1000)


class MainTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name)
        self.binary = self.root / "crossdesk"
        self.binary.write_bytes(b"")
        self.report = self.root / "dist" / "gate" / "release-smoke" / "macos.json"
        # --work-root là thư mục cha đã có sẵn nội dung của người khác; lượt chạy không được xoá nó.
        self.work = self.root / "work"
        self.work.mkdir()
        self.sentinel = self.work / "keep-me.txt"
        self.sentinel.write_text("not the smoke's\n", encoding="utf-8")

    def tearDown(self):
        self.directory.cleanup()

    def main(self, binary=None, work_root=None, extra=()):
        argv = ["--binary", str(binary or self.binary), "--out", str(self.root / "out"), "--work-root",
                str(work_root or self.work), "--report", str(self.report), "--version", "v9.9.9-1-20991231",
                *extra]
        output = io.StringIO()
        with saved_signal_handlers(), contextlib.redirect_stdout(output), contextlib.redirect_stderr(io.StringIO()):
            code = smoke.main(argv)
        return code, output.getvalue(), json.loads(self.report.read_text(encoding="utf-8"))

    def assert_work_root_untouched(self):
        self.assertEqual(sorted(path.name for path in self.work.iterdir()), [self.sentinel.name])
        self.assertEqual(self.sentinel.read_text(encoding="utf-8"), "not the smoke's\n")

    @contextlib.contextmanager
    def firewall(self, macos_state=False, windows_changes=()):
        with mock.patch.object(smoke, "macos_firewall_on", return_value=macos_state), \
                mock.patch.object(smoke, "windows_firewall_snapshot", return_value={}), \
                mock.patch.object(smoke, "windows_firewall_changes", return_value=list(windows_changes)):
            yield

    def test_missing_binary_writes_a_failing_report(self):
        code, output, report = self.main(self.root / "missing")
        self.assertEqual(code, 1)
        self.assertIn("RELEASE-SMOKE FAIL setup: no binary", output)
        self.assertEqual((report["ok"], report["skipped"], report["version"]), (False, False, "9.9.9-1-20991231"))
        self.assertTrue(report["error"].startswith("setup: no binary"))

    @SMOKE_PLATFORM
    def test_passing_run_prints_both_roles_and_ok(self):
        with self.firewall(), mock.patch.object(smoke, "run", return_value=(passing_reports(), [])):
            code, output, report = self.main()
        self.assertEqual(code, 0)
        self.assertEqual(len(re.findall(r"^RELEASE-SMOKE PASS ", output, re.M)), 2)
        self.assertIn("RELEASE-SMOKE OK", output.splitlines())
        self.assertEqual((report["ok"], report["firewall_checked"]), (True, True))
        self.assert_work_root_untouched()

    @SMOKE_PLATFORM
    def test_unexpected_error_still_writes_a_failing_report(self):
        with self.firewall(), mock.patch.object(smoke, "run", side_effect=RuntimeError(f"boom {FAKE_ADDRESS}")):
            code, output, report = self.main()
        self.assertEqual(code, 1)
        self.assertEqual(report["error"], "unexpected RuntimeError: boom <ip>")
        self.assertNotIn(FAKE_ADDRESS, output)
        self.assert_work_root_untouched()

    @SMOKE_PLATFORM
    def test_run_works_in_its_own_child_of_the_work_root(self):
        seen = []

        def fake_run(binary, work, out, min_frames, deadline):
            seen.append(Path(work))
            (Path(work) / "host-profile").mkdir()
            return passing_reports(), []

        with self.firewall(), mock.patch.object(smoke, "run", side_effect=fake_run):
            code, _, _ = self.main()
        self.assertEqual(code, 0)
        self.assertEqual(seen[0].parent, self.work)
        self.assertTrue(seen[0].name.startswith("crossdesk-release-work-"))
        self.assert_work_root_untouched()

        # Thư mục cha chưa có thì lượt chạy tạo ra rồi dọn luôn, như trước.
        shutil.rmtree(self.work)
        with self.firewall(), mock.patch.object(smoke, "run", side_effect=fake_run):
            code, _, _ = self.main()
        self.assertEqual(code, 0)
        self.assertFalse(self.work.exists())

    @SMOKE_PLATFORM
    def test_host_binary_is_a_second_build_for_the_host_only(self):
        other = self.root / "older"
        other.write_bytes(b"older build")
        seen = []

        def fake_run(binary, work, out, min_frames, deadline, host_binary=None):
            seen.append((Path(binary).name, host_binary and Path(host_binary).name))
            return passing_reports(), []

        with self.firewall(), mock.patch.object(smoke, "run", side_effect=fake_run):
            code, _, _ = self.main(extra=["--host-binary", str(other)])
            self.assertEqual(code, 0)
            code, _, report = self.main(extra=["--host-binary", str(self.root / "missing")])
        self.assertEqual(seen, [(self.binary.name, "older")])
        self.assertEqual(code, 1)
        self.assertTrue(report["error"].startswith("setup: no binary at"))

    @SMOKE_PLATFORM
    def test_relative_work_root_reaches_the_apps_as_an_absolute_path(self):
        # App từ chối hồ sơ kiểm thử có đường dẫn tương đối. Python 3.9-3.11 trả về đường dẫn tương đối
        # từ mkdtemp khi dir tương đối (3.12 thì không), nên bản giả bên dưới giữ cách cũ trên mọi bản Python.
        real_mkdtemp = tempfile.mkdtemp
        seen = []

        def old_mkdtemp(prefix=None, dir=None):
            path = real_mkdtemp(prefix=prefix, dir=dir)
            return path if dir is None or os.path.isabs(dir) else os.path.relpath(path)

        def fake_run(binary, work, out, min_frames, deadline):
            seen.append(Path(work))
            return passing_reports(), []

        previous = os.getcwd()
        os.chdir(self.root)
        try:
            with self.firewall(), mock.patch.object(smoke, "run", side_effect=fake_run), \
                    mock.patch.object(smoke.tempfile, "mkdtemp", side_effect=old_mkdtemp):
                code, _, _ = self.main(work_root=self.work.name)
        finally:
            os.chdir(previous)
        self.assertEqual(code, 0)
        self.assertTrue(seen[0].is_absolute(), seen[0])
        self.assertEqual(seen[0].parent.resolve(), self.work.resolve())
        self.assert_work_root_untouched()

    @unittest.skipUnless(sys.platform == "darwin", "the macOS application firewall check")
    def test_macos_refuses_to_listen_behind_the_application_firewall(self):
        for state in (True, None):
            with self.subTest(state=state), self.firewall(macos_state=state), \
                    mock.patch.object(smoke, "run", side_effect=AssertionError("must not run")):
                code, _, report = self.main()
                self.assertEqual(code, 1)
                self.assertTrue(report["error"].startswith("refused: the macOS application firewall is on"))
                self.assertFalse(report["firewall_checked"])
                self.assert_work_root_untouched()

    @SMOKE_PLATFORM
    def test_windows_checks_the_firewall_even_when_the_run_is_stopped(self):
        # Hai hàm PowerShell đã giả lập, nên nhánh Windows chạy được trên mọi máy.
        rule_problem = "Windows created a firewall rule for the test exe; removed"
        for stop in (smoke.SmokeStopped("stopped by SIGTERM"), RuntimeError("boom")):
            with self.subTest(stop=type(stop).__name__), self.firewall(windows_changes=[rule_problem]), \
                    mock.patch.object(smoke, "CHECK_WINDOWS_FIREWALL", True), \
                    mock.patch.object(smoke, "run", side_effect=stop):
                code, _, report = self.main()
            self.assertEqual(code, 1)
            self.assertTrue(report["firewall_checked"])
            # Lý do lượt chạy dừng đứng đầu và là trường error; vấn đề tường lửa vẫn có mặt sau nó.
            reason = "stopped by SIGTERM" if isinstance(stop, smoke.SmokeStopped) else "unexpected RuntimeError: boom"
            self.assertEqual(report["problems"], [reason, rule_problem])
            self.assertEqual(report["error"], reason)


class WiringGateTest(unittest.TestCase):
    """Cổng release-smoke-wiring đạt trên repo và bắt từng chốt bị gỡ trên một bản chép."""

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name)
        paths = {entry[0] for entry in smoke_gates.REQUIRED}
        paths |= {smoke_gates.DEVICES, smoke_gates.DRIVER, smoke_gates.LOCAL_CLIPBOARD}
        for path in paths:
            (self.root / path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(REPO / path, self.root / path)

    def tearDown(self):
        self.directory.cleanup()

    def edit(self, path, old, new, count=1):
        file = self.root / path
        text = file.read_text(encoding="utf-8")
        self.assertIn(old, text)
        file.write_text(text.replace(old, new, count), encoding="utf-8")

    def test_repository_passes(self):
        self.assertEqual(smoke_gates.wiring_problems(REPO), [])
        self.assertEqual(smoke_gates.wiring_problems(self.root), [])

    def test_each_required_wiring_is_caught_when_removed(self):
        for path, what, pattern in smoke_gates.REQUIRED:
            with self.subTest(what=what):
                file = self.root / path
                original = file.read_text(encoding="utf-8")
                # Cổng đọc mã C++ đã bỏ comment, nên bản đột biến cũng viết từ văn bản đã bỏ comment.
                base = smoke_gates.without_comments(original) if path.startswith(smoke_gates.APP) else original
                mutated, count = re.subn(pattern, "\n", base)
                self.assertGreater(count, 0)
                file.write_text(mutated, encoding="utf-8")
                try:
                    self.assertIn(f"{path}: {what}", smoke_gates.wiring_problems(self.root))
                finally:
                    file.write_text(original, encoding="utf-8")

    def test_device_factory_without_the_smoke_branch_is_caught(self):
        text = (self.root / smoke_gates.DEVICES).read_text(encoding="utf-8")
        guard = re.search(r"release_smoke::Active\(\)\s*\?\s*release_smoke::NewKeyboardCapturer\(\)\s*:\s*", text)
        self.assertIsNotNone(guard)
        self.edit(smoke_gates.DEVICES, guard.group(0), "")
        problems = smoke_gates.wiring_problems(self.root)
        self.assertEqual(len([line for line in problems if "a real device is created without" in line]), 1)

    def test_device_guard_flag_must_come_from_the_smoke_switch(self):
        assignment = re.search(r"const bool (\w+) = release_smoke::Active\(\);",
                               (self.root / smoke_gates.DEVICES).read_text(encoding="utf-8"))
        self.assertIsNotNone(assignment)
        self.edit(smoke_gates.DEVICES, assignment.group(0), f"const bool {assignment.group(1)} = false;")
        self.assertTrue(any("a real device is created without" in line
                            for line in smoke_gates.wiring_problems(self.root)))

    def test_listener_opened_before_the_device_check_is_caught(self):
        accept = "runtime_.lan_->SetAccepting(true);"
        self.edit(smoke_gates.DRIVER, accept, "")
        self.edit(smoke_gates.DRIVER, "void PollHost(Clock::time_point now) {",
                  "void PollHost(Clock::time_point now) {\n    " + accept)
        self.assertIn(f"{smoke_gates.DRIVER}: PollHost must check its devices before opening the listener "
                      "(before it opens the listener)", smoke_gates.wiring_problems(self.root))

    def test_extra_listener_opening_before_the_device_check_is_caught(self):
        # Lời gọi đúng chỗ vẫn còn phía sau; chỉ đếm thứ tự thì lời gọi chen trước lọt qua.
        check = "      if (!release_smoke::IsSynthetic(runtime_.devices_.screen_capturer_)) {\n"
        self.edit(smoke_gates.DRIVER, check, "      runtime_.lan_->SetAccepting(true);\n" + check)
        self.assertIn(f"{smoke_gates.DRIVER}: expected exactly one SetAccepting call that can open the listener, "
                      "found 2", smoke_gates.wiring_problems(self.root))
        self.edit(smoke_gates.DRIVER, "      runtime_.lan_->SetAccepting(true);\n" + check, check)
        self.edit(smoke_gates.DRIVER, check, "      runtime_.lan_->SetAccepting(ready);\n" + check)
        self.assertIn(f"{smoke_gates.DRIVER}: expected exactly one SetAccepting call that can open the listener, "
                      "found 2", smoke_gates.wiring_problems(self.root))

    def test_unguarded_local_clipboard_call_is_caught(self):
        text = (self.root / smoke_gates.LOCAL_CLIPBOARD).read_text(encoding="utf-8")
        guarded = re.search(r"if \(!InMemory\(\)\) (?=\S)", text)
        self.assertIsNotNone(guarded)
        self.edit(smoke_gates.LOCAL_CLIPBOARD, guarded.group(0), "")
        problems = smoke_gates.wiring_problems(self.root)
        self.assertTrue(any("is not behind if (!InMemory())" in line for line in problems))

    def test_direct_clipboard_calls_outside_local_clipboard_are_caught(self):
        sample = self.root / smoke_gates.APP / "gui" / "features" / "sample" / "sample.cpp"
        sample.parent.mkdir(parents=True)
        sample.write_text("// Clipboard::SetText(comment)\nnamespace rc = rich_clipboard;\n"
                          "void A() { rc::Write(x); }\nusing namespace crossdesk::rich_clipboard;\n"
                          "void B() { SDL_SetClipboardText(\"x\"); }\n", encoding="utf-8")
        problems = [line for line in smoke_gates.wiring_problems(self.root) if "sample.cpp" in line]
        relative = sample.relative_to(self.root).as_posix()
        self.assertEqual(problems, [
            f"{relative}: `using namespace rich_clipboard` hides real clipboard calls; use local_clipboard.h",
            f"{relative}:3: calls the real clipboard directly (rc::Write); go through local_clipboard.h so test "
            "profiles never touch the user's clipboard",
            f"{relative}:5: calls the real clipboard directly (SDL_SetClipboardText); go through "
            "local_clipboard.h so test profiles never touch the user's clipboard",
        ])


if __name__ == "__main__":
    unittest.main()
