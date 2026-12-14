"""Test phần đọc số đo và kiểm tra của scripts/verify/minirtc_bench.py (không cần build MiniRTC)."""

import os
import sys
import unittest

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


if __name__ == "__main__":
    unittest.main()
