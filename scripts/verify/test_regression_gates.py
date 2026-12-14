#!/usr/bin/env python3
"""Test cho chính các cổng: bộ quét ssh, bộ đếm đường dẫn, đặc tả tag và bộ kiểm transcript.

Cổng chỉ có giá trị khi nó bắt được lỗi; các ca ở đây giữ cho bộ quét không lặng lẽ trở nên
dễ dãi (bỏ sót ssh thiếu -n) hay khó tính (báo nhầm ssh đã an toàn).
"""

from __future__ import annotations

import io
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import prove_regressions  # noqa: E402
import regression_gates as gates  # noqa: E402
import run_checks  # noqa: E402
import slint_tokens_gate  # noqa: E402


def flagged(script):
    return len(gates.ssh_stdin_problems(script, "fixture.sh"))


class SshStdinScannerTest(unittest.TestCase):
    # Mỗi ca: (mô tả, script, số lời gọi ssh bị báo).
    CASES = [
        ("plain call", "ssh host uptime\n", 1),
        ("-n", "ssh -n host uptime\n", 0),
        ("-n inside a flag group", "ssh -qn host uptime\n", 0),
        ("-n after other options", "ssh -o BatchMode=yes -p 22 -n host uptime\n", 0),
        ("-n after the host, as OpenSSH allows", "ssh host -n uptime\n", 0),
        ("-n belongs to the remote command", "ssh host uptime -n\n", 1),
        ("-n hidden in an option argument", "ssh -o 'X=-n' host uptime\n", 1),
        ("-p takes the next word", "ssh -p -n host uptime\n", 1),
        ("stdin redirected from /dev/null", "ssh host uptime </dev/null\n", 0),
        ("stdin from a file", "ssh host 'cat > x' < local.txt\n", 0),
        ("here-doc", "ssh host bash <<'EOF'\necho hi\nEOF\n", 0),
        ("here-string", "ssh host bash <<< 'echo hi'\n", 0),
        ("piped input", "tar c . | ssh host 'tar x'\n", 0),
        ("process substitution is not stdin", "ssh host diff - <(cat a)\n", 1),
        ("stdin from process substitution", "ssh host 'cat > x' < <(cat a)\n", 0),
        ("array with -n", 'SSH_OPTS=(-o BatchMode=yes -n)\nssh "${SSH_OPTS[@]}" host uptime\n', 0),
        ("array without -n", 'SSH_OPTS=(-o BatchMode=yes)\nssh "${SSH_OPTS[@]}" host uptime\n', 1),
        ("unknown array", 'ssh "${OTHER[@]}" host uptime\n', 1),
        ("after if", "if ssh host true; then echo ok; fi\n", 1),
        ("inside command substitution", 'out=$(ssh host uptime)\n', 1),
        ("after &&", "true && ssh host uptime\n", 1),
        ("wrapped by nice -n", "nice -n 19 ssh host uptime\n", 1),
        ("wrapped by timeout", "timeout 10 ssh -n host uptime\n", 0),
        ("absolute path", "/usr/bin/ssh host uptime\n", 1),
        ("marker on the same line", "ssh host 'cat > x'  # ssh-stdin: intentional\n", 0),
        ("marker on the previous line", "# ssh-stdin: intentional\nssh host 'cat > x'\n", 0),
        ("comment only", "# ssh host uptime\n", 0),
        ("inside a string", 'echo "run ssh host uptime later"\n', 0),
        ("not ssh", "sshpass -p x scp a host:b\n", 0),
        ("line continuation", "ssh \\\n  -n host uptime\n", 0),
    ]

    def test_cases(self):
        for description, script, expected in self.CASES:
            with self.subTest(description):
                self.assertEqual(flagged(script), expected, script)

    def test_problem_names_the_line(self):
        problems = gates.ssh_stdin_problems("echo a\n\nssh host uptime\n", "x.sh")
        self.assertEqual(len(problems), 1)
        self.assertTrue(problems[0].startswith("x.sh:3: "), problems[0])


class NsisCommentTest(unittest.TestCase):
    def test_strip(self):
        self.assertEqual(gates.strip_nsis_comment("StrCpy $0 1 ; note"), "StrCpy $0 1 ")
        self.assertEqual(gates.strip_nsis_comment("# whole line"), "")
        self.assertEqual(gates.strip_nsis_comment('StrCpy $0 "a;b" # c'), 'StrCpy $0 "a;b" ')


class UserPathCountsTest(unittest.TestCase):
    def test_ascii_and_utf16(self):
        self.assertEqual(gates.user_path_counts(b"x/Users/alice/src/a.cpp\0")["ascii"], 1)
        wide = "C:\\Users\\Bob\\src\\a.cpp".encode("utf-16-le")
        self.assertEqual(gates.user_path_counts(wide)["utf-16le"], 1)
        self.assertEqual(gates.user_path_counts(b"\0" + wide)["utf-16le"], 1)

    def test_linux_home_of_another_account(self):
        # Artefact build trên WSL bằng tài khoản khác với máy đang quét vẫn phải bị bắt.
        self.assertEqual(gates.user_path_counts(b"\x7fELF/home/wslbuilder/build/main.cpp\0")["ascii"], 1)
        wide = "/home/wslbuilder/build/main.cpp".encode("utf-16-le")
        self.assertEqual(gates.user_path_counts(wide)["utf-16le"], 1)

    def test_shared_locations_are_not_leaks(self):
        data = b"/Users/Shared/x C:\\Users\\Public\\y /usr/lib/z ~/src"
        self.assertEqual(sum(gates.user_path_counts(data).values()), 0)


class VersionSpecTest(unittest.TestCase):
    def test_publish_shape(self):
        for tag in gates.FIXED_TAGS:
            self.assertTrue(gates.spec_publish(tag), tag)
        for tag in gates.BAD_TAGS + gates.DRY_TAGS:
            self.assertFalse(gates.spec_publish(tag), tag)

    def test_dry_shape(self):
        for tag in gates.DRY_TAGS:
            self.assertTrue(gates.spec_dry(tag), tag)
        for tag in ("v1.7.7-1000-dry", "v1.7.7-3-4-20261126x", "1.7.7-3-dry"):
            self.assertFalse(gates.spec_dry(tag), tag)

    def test_bundle_version(self):
        self.assertEqual(gates.spec_bundle("v1.7.7-3-20261126"), ("1.7.7003", "1.7.7"))
        self.assertEqual(gates.spec_bundle("v1.7.8-012-20261203"), ("1.7.8012", "1.7.8"))

    def test_bundle_order_ignores_date(self):
        self.assertLess(gates.bundle_key("v1.7.7-999-20991231"), gates.bundle_key("v1.7.8-0-20250101"))
        self.assertEqual(gates.bundle_key("v1.7.7-3-20261126"), gates.bundle_key("v1.7.7-3-20270101"))


class TranscriptValidatorTest(unittest.TestCase):
    PLATFORM = "windows"
    TOKEN = "abc123"

    def transcript(self, statuses=None, token=None, end=True, plan=None, summary=None):
        names = run_checks.plan_names(False) if plan is None else plan
        statuses = statuses or {}
        lines = [f"VERIFY-BEGIN platform={self.PLATFORM} token={self.TOKEN} commit=deadbeef",
                 "VERIFY-INFO python=3.12 cxx=g++ nlohmann=found",
                 "VERIFY-PLAN " + " ".join(names)]
        counts = {"PASS": 0, "FAIL": 0, "SKIP": 0}
        for name in names:
            status = statuses.get(name, "PASS")
            counts[status] += 1
            lines.append("  | detail")
            lines.append(f"VERIFY-RESULT {name} {status} 0.1s ok")
        if summary is None:
            summary = f"VERIFY-SUMMARY pass={counts['PASS']} fail={counts['FAIL']} skip={counts['SKIP']}"
        lines.append(summary)
        if end:
            lines.append(f"VERIFY-END {token or self.TOKEN}")
        return "\r\n".join(lines) + "\r\n"

    def check(self, text):
        return run_checks.validate_transcript(text, self.PLATFORM, self.TOKEN, False)[0]

    def test_good_transcript(self):
        self.assertEqual(self.check(self.transcript({"shellcheck": "SKIP", "macos-helper-layout": "SKIP"})), [])

    def test_noise_around_the_protocol_is_ignored(self):
        text = "Warning: Permanently added host\n" + self.transcript() + "logout\n"
        self.assertEqual(self.check(text), [])

    def test_failure(self):
        self.assertTrue(self.check(self.transcript({"ssh-stdin": "FAIL"})))

    def test_disallowed_skip(self):
        self.assertTrue(self.check(self.transcript({"version-format": "SKIP"})))

    def test_cut_short(self):
        self.assertTrue(self.check(self.transcript(end=False)))

    def test_stale_token(self):
        self.assertTrue(self.check(self.transcript(token="other")))

    def test_missing_check(self):
        self.assertTrue(self.check(self.transcript(plan=run_checks.plan_names(False)[:-1])))

    def test_summary_mismatch(self):
        self.assertTrue(self.check(self.transcript(summary="VERIFY-SUMMARY pass=1 fail=0 skip=0")))

    def test_empty(self):
        self.assertTrue(self.check(""))

    def test_wrong_platform(self):
        text = self.transcript().replace("platform=windows", "platform=wsl")
        self.assertTrue(self.check(text))

    def test_artefact_plan(self):
        names = run_checks.plan_names(True)
        text = self.transcript(plan=names)
        self.assertEqual(run_checks.validate_transcript(text, self.PLATFORM, self.TOKEN, True)[0], [])
        self.assertTrue(run_checks.validate_transcript(text, self.PLATFORM, self.TOKEN, False)[0])

    def test_long_run_needs_long_mode_in_transcript(self):
        """Máy xa cũ bỏ qua --long rồi chạy bản ngắn: lượt đó không được tính là lượt dài."""
        short = self.transcript().replace("nlohmann=found", "nlohmann=found mode=short")
        long = self.transcript().replace("nlohmann=found", "nlohmann=found mode=long")
        validate = run_checks.validate_transcript
        self.assertTrue(validate(short, self.PLATFORM, self.TOKEN, False, long_mode=True)[0])
        self.assertTrue(validate(self.transcript(), self.PLATFORM, self.TOKEN, False, long_mode=True)[0])
        self.assertEqual(validate(long, self.PLATFORM, self.TOKEN, False, long_mode=True)[0], [])
        self.assertEqual(validate(short, self.PLATFORM, self.TOKEN, False)[0], [])

    def test_gui_plan(self):
        """Lượt có --windows-gui phải chạy fuzzer và ghi gui-window-capture là SKIP, không phải PASS."""
        validate = run_checks.validate_transcript
        names = run_checks.plan_names(False, True, self.PLATFORM)
        self.assertIn("gui-smoke-fuzz", names)
        self.assertIn("gui-window-capture", names)
        good = self.transcript({"gui-window-capture": "SKIP"}, plan=names)
        self.assertEqual(validate(good, self.PLATFORM, self.TOKEN, False, gui=True)[0], [])
        # Máy xa làm rơi --gui-binary: thiếu cổng GUI thì không được tính là đạt.
        self.assertTrue(validate(self.transcript(), self.PLATFORM, self.TOKEN, False, gui=True)[0])
        # Kế hoạch có cổng GUI mà lượt chạy không đòi: kế hoạch lệch, không đạt.
        self.assertTrue(validate(good, self.PLATFORM, self.TOKEN, False)[0])
        # Fuzzer không được bỏ qua.
        skipped = self.transcript({"gui-window-capture": "SKIP", "gui-smoke-fuzz": "SKIP"}, plan=names)
        self.assertTrue(validate(skipped, self.PLATFORM, self.TOKEN, False, gui=True)[0])

    def test_gui_plan_on_macos(self):
        """Trên Mac fuzzer chụp chính cửa sổ thật, nên không có mục gui-window-capture nào để bỏ qua."""
        names = run_checks.plan_names(False, True, "macos")
        self.assertIn("gui-smoke-fuzz", names)
        self.assertNotIn("gui-window-capture", names)
        self.assertNotIn("macos", run_checks.ALLOWED_SKIPS["gui-window-capture"])
        self.assertNotIn("gui-smoke-fuzz", run_checks.plan_names(False, False, "macos"))

    def test_window_capture_gate_reports_skipped(self):
        """Cổng ảnh cửa sổ thật luôn SKIP, và lý do phải nói rõ đây không phải một lượt đạt."""
        context = gates.Context(Path(__file__).resolve().parents[2])
        status, reason = gates.run_gate("gui-window-capture", context)
        self.assertEqual(status, "SKIP")
        self.assertIn("SKIPPED, not a pass", reason[0])


class SkipPolicyTest(unittest.TestCase):
    """Lượt chạy trực tiếp (không qua --validate) cũng phải đỏ khi SKIP không được phép."""

    def test_allowed_skip_stays_skip(self):
        self.assertEqual(run_checks.enforce_skip_policy("shellcheck", "wsl", "SKIP", "no shellcheck"),
                         ("SKIP", "no shellcheck"))

    def test_disallowed_skip_fails(self):
        status, reason = run_checks.enforce_skip_policy("version-order-cpp", "wsl", "SKIP", "no nlohmann")
        self.assertEqual(status, "FAIL")
        self.assertIn("no nlohmann", reason)
        self.assertEqual(run_checks.enforce_skip_policy("shellcheck", "macos", "SKIP", "x")[0], "FAIL")

    def test_other_statuses_are_untouched(self):
        self.assertEqual(run_checks.enforce_skip_policy("version-format", "wsl", "PASS", "ok"), ("PASS", "ok"))
        self.assertEqual(run_checks.enforce_skip_policy("version-format", "wsl", "FAIL", "x"), ("FAIL", "x"))


@unittest.skipIf(os.name == "nt", "remote_run.sh runs on POSIX paths; Windows passes it /c/... paths from Git Bash")
class RemoteRunTest(unittest.TestCase):
    """remote_run.sh chỉ làm việc trong .../crossdesk-verify/run-<token> của đúng lượt chạy."""

    SCRIPT = Path(__file__).resolve().parent / "remote_run.sh"
    STUB = "#!/usr/bin/env bash\necho \"stub $*\"\nexit 3\n"

    def run_script(self, run_dir, token, *extra):
        return subprocess.run([gates.bash_executable(), str(self.SCRIPT), str(run_dir), token, "abc", "wsl", *extra],
                              capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL)

    def prepare(self, base):
        run_dir = base / "crossdesk-verify" / "run-ab12"
        run_dir.mkdir(parents=True)
        stub = self.STUB.encode()
        with tarfile.open(run_dir / "tree.tgz", "w:gz") as archive:
            info = tarfile.TarInfo("scripts/verify/run_checks.sh")
            info.size, info.mode = len(stub), 0o755
            archive.addfile(info, io.BytesIO(stub))
        return run_dir

    def test_refuses_foreign_directories(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            for run_dir, token in ((base / "build" / "run-ab12", "ab12"),
                                   (base / "crossdesk-verify" / "run-ab12", "cd34"),
                                   (base / "crossdesk-verify", "ab12"),
                                   (base / "crossdesk-verify" / "run-AB12", "AB12")):
                with self.subTest(run_dir=run_dir.name, token=token):
                    self.assertEqual(self.run_script(run_dir, token).returncode, 2)

    def test_runs_in_its_own_directory_and_cleans_up(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory) / "crossdesk-verify"
            run_dir, stale, fresh = base / "run-ab12", base / "run-0ld", base / "run-ffff"
            for item in (run_dir, stale, fresh):
                item.mkdir(parents=True)
            old = time.time() - 13 * 3600
            os.utime(stale, (old, old))
            stub = self.STUB.encode()
            with tarfile.open(run_dir / "tree.tgz", "w:gz") as archive:
                info = tarfile.TarInfo("scripts/verify/run_checks.sh")
                info.size, info.mode = len(stub), 0o755
                archive.addfile(info, io.BytesIO(stub))
            result = self.run_script(run_dir, "ab12")
            self.assertEqual(result.returncode, 3, result.stderr)
            self.assertIn("stub --platform wsl --token ab12", result.stdout)
            self.assertFalse((run_dir / "tree").exists())
            self.assertFalse((run_dir / "tree.tgz").exists())
            self.assertFalse(stale.exists())
            self.assertTrue(fresh.exists())

    def test_passes_the_gui_binary_through(self):
        """verify_local.sh --windows-gui chỉ có tác dụng khi remote_run.sh chuyển cờ tới run_checks."""
        with tempfile.TemporaryDirectory() as directory:
            run_dir = self.prepare(Path(directory))
            result = self.run_script(run_dir, "ab12", "--long", "--gui-binary", "C:/build/x/crossdesk.exe")
            self.assertEqual(result.returncode, 3, result.stderr)
            self.assertIn("stub --platform wsl --token ab12 --long --gui-binary C:/build/x/crossdesk.exe",
                          result.stdout)

    def test_rejects_unknown_or_incomplete_flags(self):
        with tempfile.TemporaryDirectory() as directory:
            run_dir = self.prepare(Path(directory))
            for extra in (("--gui",), ("--gui-binary",), ("--gui-binary", ""), ("extra",)):
                with self.subTest(extra=extra):
                    result = self.run_script(run_dir, "ab12", *extra)
                    self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                    self.assertNotIn("stub", result.stdout)


class SlintBareColorNameTest(unittest.TestCase):
    """Bộ quét tên màu trần của cổng slint-tokens: bắt màu viết bằng tên ở mọi chỗ là giá trị, nhưng
    không báo nhầm chỗ khai báo một tên trùng tên màu (biến thể enum, tham số, thuộc tính, id), và không
    để một khai báo như vậy che mất màu thật ở chỗ khác."""

    # Mỗi ca: (mô tả, mã Slint, các màu bị báo).
    CASES = [
        ("assignment", "component A { Rectangle { background: white; } }", ["white"]),
        ("binding block", "component A { property <color> c: { return white; } }", ["white"]),
        ("ternary", "component A { property <color> c: x ? (white) : black; }", ["white", "black"]),
        ("enum variants", "export enum ConnectionIndicator { green, orange, red }\n", []),
        ("enum variant in use", "component A { property <ConnectionIndicator> s: ConnectionIndicator.red; }", []),
        ("function parameters and their use",
         "component A { function pick(red: bool, green: int) -> int { return red ? green : 1; } }", []),
        ("color after a function that has a color-named parameter",
         "component A { function pick(red: bool) -> int { return red ? 1 : 2; } Rectangle { background: red; } }",
         ["red"]),
        ("callback parameter, then a color", "component A { callback tint(white: bool); Rectangle { background: white; } }",
         ["white"]),
        ("property named like a color, declared and used qualified",
         "component A { in property <bool> white; Rectangle { visible: root.white; } }", []),
        ("property named like a color, used bare", "component A { in property <bool> white; visible: white; }",
         ["white"]),
        ("property named like a color in another component",
         "component A { in property <bool> white; }\ncomponent B { Rectangle { background: white; } }", ["white"]),
        ("element id", "component A { white := Rectangle {} Text { color: white.background; } }", []),
        ("conditional element id, then a color in a sibling binding",
         "component A { if root.enabled: white := Rectangle {} background: white; }", ["white"]),
        ("component named like a color, then a color in a later component",
         "component white inherits Rectangle {}\ncomponent A { background: white; }", ["white"]),
        ("struct field", "struct S { red: color, white: int }", []),
        ("struct literal field, then a color",
         "component A { property <S> s: { red: 1 }; Rectangle { background: red; } }", ["red"]),
    ]

    def test_cases(self):
        for description, code, expected in self.CASES:
            with self.subTest(description):
                found = slint_tokens_gate.bare_color_names(slint_tokens_gate.blank_strings_and_comments(code))
                self.assertEqual([name for _, name in found], expected)


class SlintLengthBindingTest(unittest.TestCase):
    """Độ dài viết thẳng bị bắt ở mọi dạng gán: binding thường, khối binding, gán trong callback."""

    CASES = (
        ("plain binding", "Text { font-size: 12px; }", [("font-size", "12px")]),
        ("ternary", "Text { font-size: a ? 12px : 14px; }", [("font-size", "12px"), ("font-size", "14px")]),
        ("block binding", "Text { font-size: { return 99px; } }", [("font-size", "99px")]),
        ("nested block binding", "Rectangle { border-radius: { if (a) { return 17px; } return 3px; } }",
         [("radius", "17px"), ("radius", "3px")]),
        ("callback assignment", "T { clicked => { root.font-size = 13px; self.spacing += 2px; } }",
         [("font-size", "13px"), ("spacing", "2px")]),
        ("state condition is not a binding", "T { states [ s when compact-spacing: { padding: 4px; } ] }",
         [("spacing", "4px")]),
        ("comparison and two-way binding", "T { if a == 4px: Rectangle {} x <=> root.spacing; }", []),
        ("zero length", "Rectangle { border-width: 0px; }", []),
        ("width breakpoint in a block condition (PR 34 Devin)",
         "R { border-radius: { if self.width < 480px { return Radius.control; } return Radius.large; } }", []),
        ("literal returned under a width breakpoint",
         "R { border-radius: { if (self.width < 480px) { return 6px; } return Radius.large; } }", [("radius", "6px")]),
        ("width breakpoint in a ternary", "T { padding: self.width >= 600px ? Space.lg : 6px; }", [("spacing", "6px")]),
        ("state condition comparing to a spacing property (PR 34 Devin)",
         "T { states [ compact when self.width < compact-spacing: { width: 100px; padding: 4px; } ] }",
         [("spacing", "4px")]),
        ("ternary branch name inside a block binding", "T { font-size: { return a ? small : 4px; } }",
         [("font-size", "4px")]),
        ("property declarations", "T { in property <[length]> sizes: [4px]; out property <length> gap-spacing: 8px; }",
         [("spacing", "8px")]),
        ("binding right after @children (PR 34 Devin)", "R { @children\n    border-radius: 6px; }", [("radius", "6px")]),
        ("property declared right after @children",
         "R { @children in property <length> gap-spacing: 8px; }", [("spacing", "8px")]),
        ("negative spacing (PR 34 Codex)", "HorizontalLayout { spacing: -8px; }", [("spacing", "-8px")]),
        ("negative length after an operator", "T { padding: (-4px) + a; x: 0px; }", [("spacing", "-4px")]),
        ("binary minus keeps the length", "T { padding: a -6px; spacing: a - 2px; }",
         [("spacing", "-6px"), ("spacing", "2px")]),
        ("hyphenated name is not a negative length", "T { padding: gap-8px; }", []),
    )

    def test_cases(self):
        for description, code, expected in self.CASES:
            with self.subTest(description):
                found = slint_tokens_gate.find_literals(code)
                self.assertEqual([(kind, value) for _, kind, value in found], expected)


class ProveScenariosTest(unittest.TestCase):
    """Giữ các kịch bản của prove_regressions.py khớp với cây mã mà không phải biên dịch gì.

    Chạy được cả trên máy xa, nơi cây mã là bản giải nén không có .git: chỉ kiểm phần đột biến.
    """

    def test_every_scenario_targets_a_planned_check(self):
        planned = set(run_checks.plan_names(artefacts=True, gui=True))
        for check, bug_class, _, _, _ in prove_regressions.SCENARIOS:
            self.assertIn(check, planned)
            self.assertEqual(run_checks.bug_class(check), str(bug_class), check)

    def test_every_bug_class_has_a_scenario(self):
        # Bộ test Python không gắn với lớp lỗi nào (lớp "-"), nên kịch bản của chúng không tính vào đây.
        covered = {bug_class for _, bug_class, _, _, _ in prove_regressions.SCENARIOS if bug_class != "-"}
        # Danh sách lớp là bảng trong docs/VERIFY.md, không phải một khoảng số: nhiều nhánh thêm lớp cùng lúc.
        table = (prove_regressions.ROOT / "docs/VERIFY.md").read_text(encoding="utf-8")
        documented = {int(number) for number in re.findall(r"^\| (\d+) \|", table, re.MULTILINE)}
        self.assertEqual(covered, documented)

    @unittest.skipIf(os.environ.get(prove_regressions.MUTATION_ENV), "prove_regressions.py is applying a mutation")
    def test_every_mutation_matches_exactly_once(self):
        root = prove_regressions.ROOT
        for check, _, description, operations, _ in prove_regressions.SCENARIOS:
            for operation in operations:
                if operation[0] != "replace":
                    continue
                _, path, old, _ = operation
                text = (root / path).read_text(encoding="utf-8")
                with self.subTest(check=check, scenario=description, path=path):
                    self.assertEqual(text.count(old), 1)

    def test_prove_runs_every_check_with_the_mutation_marker(self):
        # Thiếu biến này thì phép kiểm ở trên trượt dưới mọi đột biến và che việc test thật không bắt được.
        seen = []

        def fake_run(command, **options):
            seen.append(options["env"].get(prove_regressions.MUTATION_ENV))
            return subprocess.CompletedProcess(command, 0, "VERIFY-RESULT py/scripts PASS 0.1s ok\n", "")

        with mock.patch.object(prove_regressions.subprocess, "run", fake_run):
            status, _, _ = prove_regressions.run_check(Path("."), "py/scripts", None)
        self.assertEqual((status, seen), ("PASS", ["1"]))


if __name__ == "__main__":
    unittest.main()
