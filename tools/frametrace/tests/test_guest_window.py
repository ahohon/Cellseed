import csv
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import frametrace as ft


def sample(events, marked=True):
    buf = io.StringIO()
    writer = csv.writer(buf)
    header = ["frame_id", "host_monotonic_ns"]
    writer.writerow(header + (["draw_since_previous_flip"] if marked else []))
    for idx, (time, flag) in enumerate(events):
        writer.writerow([idx + 99, time] + ([flag] if marked else []))
    buf.seek(0)
    return buf


class GuestWindow(unittest.TestCase):
    def test_exact_60_flips_30_draws_after_warmup_at_large_epoch(self):
        epoch = (1 << 60) + 35
        events = [(epoch + i * 1_000_000_000 // 60, i % 2) for i in range(121)]
        result = ft.guest_window(sample(events), 1000, 1000)
        self.assertEqual((result["status"], result["guest_flip_hz"], result["draw_bearing_flip_hz"]),
                         ("complete", 60, 30))
        self.assertEqual(result["observed_flips_in_window"], 60)
        self.assertEqual(result["draw_bearing_interval_count"], 29)
        self.assertAlmostEqual(result["draw_bearing_p99_ms"], 1000 / 30, places=5)

    def test_prefix_rates_suppressed_even_when_events_were_seen(self):
        result = ft.guest_window(sample([(0, 1), (10_000_000, 1), (99_999_999, 1)]), 0, 100)
        self.assertEqual(result["status"], "incomplete")
        self.assertEqual(result["observed_draw_bearing_flips_in_window"], 3)
        for key in ("guest_flip_hz", "draw_bearing_flip_hz", "draw_bearing_p99_ms"):
            self.assertIsNone(result[key])

    def test_legacy_and_false_are_not_equivalent(self):
        events = [(0, 0), (500_000, 0), (1_000_000, 1)]
        with_flags = ft.guest_window(sample(events), 0, 1)
        without_flags = ft.guest_window(sample(events, False), 0, 1)
        self.assertEqual(with_flags["draw_bearing_flip_hz"], 0)
        self.assertIsNone(with_flags["draw_bearing_p95_ms"])
        self.assertIsNone(without_flags["draw_bearing_flip_hz"])
        self.assertEqual(with_flags["guest_flip_hz"], without_flags["guest_flip_hz"])
        self.assertEqual(ft.summary(ft.read_trace(sample(events, False), "guest")),
                         ft.summary(ft.read_trace(sample(events, True), "guest")))

    def test_window_with_no_events_and_no_intervals(self):
        result = ft.guest_window(sample([(0, 1), (4_000_000, 1)]), 1, 1)
        self.assertEqual(result["status"], "complete")
        self.assertEqual(result["guest_flip_hz"], 0)
        self.assertEqual(result["draw_bearing_interval_count"], 0)
        empty = ft.guest_window(sample([]), 0, 1)
        self.assertEqual(empty["status"], "empty")
        self.assertIsNone(empty["guest_flip_hz"])
        self.assertEqual(ft.guest_window(sample([(31,1)]), 0, 1)["status"], "incomplete")

    def test_exact_30_and_60_interval_budgets(self):
        times = [0, 16_666_666, 33_333_333, 66_666_666, 100_000_000]
        rows = [(t, 1) for t in times]
        def report(events):
            return ft.guest_window(sample(events), 0, 101)["draw_interval_budgets"]
        full = report(rows + [(101_000_000, 0)])
        self.assertEqual([(x["target_hz"], x["intervals_over_budget"]) for x in full], [(30, 1), (60, 3)])
        self.assertTrue(all(b["intervals_over_budget"] is None for b in report(rows)))

    def test_validate_even_outside_window(self):
        for events in [[(0, 0), (2_000_000, 0), (3_000_000, "")],
                       [(0, 0), (2_000_000, 1), (1_000_000, 0)]]:
            with self.assertRaises(ft.TraceError):
                ft.guest_window(sample(events), 0, 1)
        for warmup, sample_ms in ((0, 0), (-1, 1), (0, 86_400_001)):
            with self.assertRaises(ft.TraceError):
                ft.guest_window(sample([]), warmup, sample_ms)

    def test_cli_partial_and_complete(self):
        with tempfile.TemporaryDirectory() as tmp:
            trace = Path(tmp) / "trace.csv"
            cmd = [sys.executable, ft.__file__, "guest-window", str(trace), "--sample-ms", "1"]
            for newline in ("\n", "\r\n"):
                for end, code in ((999_999, 3), (1_000_000, 0)):
                    with self.subTest(newline=newline, end=end):
                        # csv.writer emits CRLF. Writing that string through
                        # Windows text-mode newline translation turns it
                        # into CRCRLF (an empty CSV row). Write exact bytes
                        # so both fixture formats are portable on Python 3.9+.
                        text = sample([(0,1),(end,1)]).read()
                        trace.write_bytes(text.replace("\r\n", newline).encode("utf-8"))
                        proc = subprocess.run(cmd, capture_output=True, text=True)
                        self.assertEqual(proc.returncode, code, proc.stderr)
                        result = json.loads(proc.stdout)
                        self.assertEqual(result["guest_flip_hz"], None if code else 1000)

            # An extra record separator or truncated row is malformed,
            # even if it is caused by the writer instead of the capture.
            # Do not silently skip rows or normalize malformed CRCRLF.
            valid = sample([(0,1),(1_000_000,1)]).read()
            for malformed in (valid.replace("\n", "\r\n"),
                              valid.rsplit(",", 1)[0] + "\r\n"):
                with self.subTest(malformed=malformed):
                    trace.write_bytes(malformed.encode("utf-8"))
                    proc = subprocess.run(cmd, capture_output=True, text=True)
                    self.assertEqual(proc.returncode, 2, proc.stderr)
                    self.assertIn("incomplete or oversized CSV row", proc.stderr)
