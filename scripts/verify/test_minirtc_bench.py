"""Test phần đọc số đo và kiểm tra của scripts/verify/minirtc_bench.py (không cần build MiniRTC)."""

import contextlib
import io
import os
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import minirtc_bench  # noqa: E402

SAMPLE = """TIMELINE t=1s media_kbps=2969 rtt_ms=-1.0
BENCH profile=lan scene=static start_bps=default hw=1 seed=1
BENCH connect_ms=205 first_frame_ms=627 sharp_ms=1547 sharp_db=38.0 final_psnr=50.3
BENCH latency_p50_ms=627.0 latency_p95_ms=627.0 versions=1 lost_versions=0 frames=149 max_gap_ms=180 recover_ms=-
BENCH proxy_media_delivered=857 dropped=0 statuses=Gathering@0.15s,Connected@0.24s log_warnings=4 log_errors=0
"""


def healthy(**overrides):
    values = {"connect_ms": 200.0, "first_frame_ms": 600.0, "sharp_ms": 1500.0, "recover_ms": None}
    values.update(overrides)
    return values


class ParseBenchTest(unittest.TestCase):
    def test_reads_numbers_dashes_and_text(self):
        values = minirtc_bench.parse_bench(SAMPLE)
        self.assertEqual(values["connect_ms"], 205.0)
        self.assertEqual(values["final_psnr"], 50.3)
        self.assertIsNone(values["recover_ms"])
        self.assertEqual(values["profile"], "lan")
        self.assertEqual(values["statuses"], "Gathering@0.15s,Connected@0.24s")
        self.assertNotIn("media_kbps", values)

    def test_median_keeps_missing_measurements_missing(self):
        merged = minirtc_bench.median_run([{"sharp_ms": 100.0, "x": 1.0}, {"sharp_ms": None, "x": 3.0},
                                           {"sharp_ms": 300.0, "x": 2.0}])
        self.assertIsNone(merged["sharp_ms"])
        self.assertEqual(merged["x"], 2.0)


class CheckResultsTest(unittest.TestCase):
    def test_healthy_matrix_passes(self):
        results = {"lan-default": healthy(), "lan-12mbps": healthy(sharp_ms=400.0),
                   "lan-outage-3s": healthy(sharp_ms=None, recover_ms=700.0)}
        self.assertEqual(minirtc_bench.check_results(results), [])

    def test_stuck_connection_and_missing_first_frame_fail(self):
        problems = minirtc_bench.check_results({"wan-default": healthy(connect_ms=None),
                                                "capped6-default": healthy(first_frame_ms=9000.0)})
        self.assertEqual(len(problems), 2)
        self.assertIn("no connection", problems[0])
        self.assertIn("no first frame", problems[1])

    def test_outage_without_recovery_fails(self):
        problems = minirtc_bench.check_results({"lan-outage-3s": healthy(recover_ms=None)})
        self.assertEqual(len(problems), 1)
        self.assertIn("did not recover", problems[0])

    def test_faster_start_must_sharpen_sooner(self):
        same = {"lan-default": healthy(), "lan-12mbps": healthy()}
        self.assertEqual(len(minirtc_bench.check_results(same)), 1)
        never = {"lan-default": healthy(), "lan-12mbps": healthy(sharp_ms=None)}
        self.assertEqual(len(minirtc_bench.check_results(never)), 1)

    def test_app_cadence_must_not_blur_text(self):
        better = {"wan-scroll-idle": healthy(final_psnr=35.4), "wan-scroll-app": healthy(final_psnr=48.6)}
        self.assertEqual(minirtc_bench.check_results(better), [])
        worse = {"wan-scroll-idle": healthy(final_psnr=48.0), "wan-scroll-app": healthy(final_psnr=35.0)}
        problems = minirtc_bench.check_results(worse)
        self.assertEqual(len(problems), 1)
        self.assertIn("blurrier", problems[0])


class BinaryAndArgumentsTest(unittest.TestCase):
    def test_target_file_is_read_from_xmake_show(self):
        text = ("The information of target(minirtc_impairment_bench):\n"
                "    kind: binary\n"
                "    \x1b[1mtargetfile\x1b[0m: build/macosx/arm64/debug/minirtc_impairment_bench\n")
        self.assertEqual(minirtc_bench.parse_target_file(text), "build/macosx/arm64/debug/minirtc_impairment_bench")
        windows = "    targetfile: build\\windows\\x64\\release\\minirtc_impairment_bench.exe\n"
        self.assertEqual(minirtc_bench.parse_target_file(windows),
                         "build\\windows\\x64\\release\\minirtc_impairment_bench.exe")
        self.assertIsNone(minirtc_bench.parse_target_file("    kind: binary\n"))

    def test_find_binary_follows_the_active_configuration(self):
        with tempfile.TemporaryDirectory() as directory:
            debug = os.path.join(directory, "minirtc_impairment_bench")
            with open(debug, "w") as handle:
                handle.write("")
            shown = subprocess.CompletedProcess([], 0, stdout=f"    targetfile: {debug}\n")
            with mock.patch.object(minirtc_bench.subprocess, "run", return_value=shown) as run:
                self.assertEqual(minirtc_bench.find_binary(), debug)
            self.assertEqual(run.call_args.args[0], ["xmake", "show", "-t", minirtc_bench.TARGET])
            missing = subprocess.CompletedProcess([], 0, stdout=f"    targetfile: {debug}.gone\n")
            with mock.patch.object(minirtc_bench.subprocess, "run", return_value=missing):
                self.assertIsNone(minirtc_bench.find_binary())
            failed = subprocess.CompletedProcess([], 1, stdout="error: unknown target\n")
            with mock.patch.object(minirtc_bench.subprocess, "run", return_value=failed):
                self.assertIsNone(minirtc_bench.find_binary())

    def test_unknown_scenario_is_rejected_before_running(self):
        with mock.patch.object(minirtc_bench.subprocess, "run") as run, \
                contextlib.redirect_stderr(io.StringIO()) as errors:
            with self.assertRaises(SystemExit) as raised:
                minirtc_bench.main(["--binary", "unused", "--only", "wan-defaut"])
        self.assertEqual(raised.exception.code, 2)
        self.assertIn("wan-defaut", errors.getvalue())
        run.assert_not_called()


if __name__ == "__main__":
    unittest.main()
