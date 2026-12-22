"""Synthetic metrics, validation and CLI integration only; not a game test."""
import csv
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from frametrace import read_trace, summary, TraceError


def stats(text, kind="synthetic", **kwargs):
    return summary(read_trace(io.StringIO(text), kind, **kwargs))


class AnalyzerTests(unittest.TestCase):
    def test_jitter_fixture_and_weighted_fps(self):
        r = stats((ROOT / "examples/synthetic-jitter.csv").read_text())
        self.assertAlmostEqual(r["mean_fps"], 10000 / 170)
        self.assertEqual((r["intervals"], r["p99_ms"], r["over_60hz_budget_pct"]), (10, 35, 10))
        self.assertAlmostEqual(r["one_pct_low_fps"], 1000 / 35)
        self.assertIn("NOT GAMEPLAY", r["scope"])

    def test_mean60_hides_a_slow_tail(self):
        r = stats("frame_ms\n" + "15\n"*11 + "35\n")
        self.assertEqual(r["mean_fps"], 60.0)
        self.assertEqual(r["p99_ms"], 35)
        self.assertEqual(r["over_60hz_budget_count"], 1)

    def test_percentiles_and_fractional_tail_round_up(self):
        ms = list(range(1, 102))
        r = stats("frame_ms\n" + "\n".join(map(str, ms)))
        self.assertEqual(r["p99_ms"], 100)
        self.assertEqual(r["slowest_one_pct_count"], 2)
        self.assertAlmostEqual(r["one_pct_low_fps"], 2000 / 201)

    def test_budget_not_rounded_and_tolerance_independent(self):
        r = stats("frame_ms\n16.666666\n16.666667\n17.166666\n17.166667\n")
        self.assertEqual(r["over_60hz_budget_count"], 3)
        self.assertEqual(r["over_budget_plus_0_5ms_count"], 1)

    def test_guest_integer_delta_without_large_epoch_precision_loss(self):
        now = 9_990_000_000_000_000_000
        r = stats(f"frame_id,host_monotonic_ns\n101,{now}\n102,{now+1}\n", "guest")
        self.assertEqual(r["intervals"], 1)
        self.assertEqual(r["mean_ms"], 0.000001)

    def test_detect_guest_duplicates_gaps_or_clock_reset(self):
        header = "frame_id,host_monotonic_ns\n13,1000\n"
        for event in ("13,2000", "15,2000", "12,2000", "14,1000", "14,999", "14,1.3", "-1,1"):
            with self.subTest(event=event), self.assertRaises(TraceError):
                stats(header + event, "guest")

    def test_incomplete_or_nonnumeric(self):
        for text in ("", "frame_ms\n", "frame_ms\n0", "frame_ms\n-1", "frame_ms\nNaN",
                     "frame_ms\ninf", "frame_ms\n,", "frame_ms\n1.1234567",
                     "frame_ms,x\n20", "frame_ms\n1,2", "frame_ms,frame_ms\n1,1",
                     "frame_ms\n\n1", "other\n23", "frame_ms\n1E7"):
            with self.subTest(text=text), self.assertRaises(TraceError):
                stats(text)

    def test_display_na_and_scope_not_guest_fps(self):
        r = stats("ProcessID,SwapChainAddress,DisplayedTime\n9,0xF,NA\n9,0xf,10\n9,0xf,30.0000000\n","presentmon")
        self.assertEqual(r["mean_fps"], 50)
        self.assertIn("not guest FPS", r["scope"])
        self.assertEqual(r["display_duration_unavailable_rows"], 1)
        self.assertEqual(r["selected_rows"], 3)
        self.assertEqual(r["stream"], {"pid":"9", "swapchain":"0xf"})

    def test_display_delta_metric(self):
        r = stats("ProcessID,SwapChainAddress,MsBetweenDisplayChange\n12,0x1,20\n","presentmon")
        self.assertEqual(r["metric"], "MsBetweenDisplayChange")
        self.assertEqual(r["mean_fps"], 50)

    def test_no_silent_host_stream_mix(self):
        h = "ProcessID,SwapChainAddress,DisplayedTime\n2,0xa,1\n2,0xb,2\n3,0xa,12\n"
        for filters in ({}, {"pid":"2"}, {"chain":"0xa"}, {"pid":"4"}):
            with self.subTest(filters=filters), self.assertRaises(TraceError):
                stats(h, "presentmon", **filters)
        r = stats(h, "presentmon", pid="2", chain="0xB")
        self.assertEqual(r["csv_rows"], 3)
        self.assertEqual(r["selected_rows"], 1)
        self.assertEqual(r["max_ms"], 2)

    def test_unknown_display_metrics_or_all_missing(self):
        for col,val in (("FrameTime", "5"), ("DisplayedTime", "NA"), ("DisplayedTime", "0")):
            with self.subTest(col=col,val=val), self.assertRaises(TraceError):
                stats(f"ProcessID,SwapChainAddress,{col}\n1,0x1,{val}\n", "presentmon")

    def test_cli_valid_and_invalid_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp)/"test.csv"
            src.write_bytes(b"\xef\xbb\xbfframe_ms\r\n20\r\n")
            cmd = [sys.executable, str(ROOT/"frametrace.py"), "synthetic", str(src)]
            r = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(json.loads(r.stdout)["mean_fps"], 50)
            src.write_text("frame_ms\n0")
            r = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(r.returncode, 2)
            self.assertIn("line 2", r.stderr)
            self.assertEqual(r.stdout, "")


if __name__ == "__main__":
    unittest.main()
