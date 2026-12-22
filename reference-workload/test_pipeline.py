"""CLI boundary tests of a real PPU/FIFO/raster test workload; no game data."""
import csv
import io
import json
from pathlib import Path
import subprocess as sp
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
BIN = Path(sys.argv.pop(1)).resolve()
REPORT = HERE / "report.py"


class Pipeline(unittest.TestCase):
    def generate(self, n, pattern):
        result = sp.run([BIN, str(n), pattern], capture_output=True, text=True, check=True)
        self.assertEqual(len(result.stdout.splitlines()), n+1)
        return result.stdout

    def measure(self, data, clock="scripted", warm=1000, window=1000, code=0):
        with tempfile.TemporaryDirectory() as td:
            f = Path(td)/"trace.csv"
            f.write_text(data, encoding="utf-8")
            run = sp.run([sys.executable, REPORT, f, "--clock", clock, "--warmup-ms", str(warm),
                          "--sample-ms", str(window)], capture_output=True, text=True)
            self.assertEqual(run.returncode, code, run.stdout+run.stderr)
            return json.loads(run.stdout) if code != 2 else None

    def test_reference_pipeline_30_then_60(self):
        for pattern, hz in (("alternate", 30), ("every", 60)):
            with self.subTest(pattern=pattern):
                r = self.measure(self.generate(121, pattern))
                self.assertEqual((r["source"],r["clock"],r["reference_hz"],r["draw_bearing_reference_hz"]),
                                 ("synthetic-reference-workload","scripted",60,hz))
                self.assertEqual(r["observed_successful_draws"],hz)
                self.assertEqual(r["draw_bearing_interval_count"],hz-1)
                self.assertAlmostEqual(r["draw_bearing_p99_ms"],1000/hz,places=5)
                self.assertEqual([x["target_hz"] for x in r["draw_interval_budgets"]], [30,60])
                self.assertGreaterEqual(r["host_observation_span_ns"],0)

    def test_rejected_and_multiple_raster_draws(self):
        zero = self.measure(self.generate(121,"reject"))
        self.assertEqual((zero["observed_successful_draws"],zero["observed_rejected_draws"],
                          zero["draw_bearing_reference_hz"]),(0,60,0))
        many = self.measure(self.generate(121,"double"))
        self.assertEqual((many["observed_successful_draws"],many["observed_rejected_draws"],
                          many["draw_bearing_reference_hz"]),(120,0,60))

    def test_draw_not_equivalent_to_changed_pixels(self):
        static = self.measure(self.generate(121,"repeat"))
        moving = self.measure(self.generate(121,"every"))
        self.assertEqual((static["draw_bearing_reference_hz"],static["observed_reference_image_changes"]), (60,0))
        self.assertEqual((moving["draw_bearing_reference_hz"],moving["observed_reference_image_changes"]), (60,60))

    def test_truncated_script_suppresses_rates(self):
        r = self.measure(self.generate(120,"alternate"),code=3)
        self.assertEqual((r["status"],r["observed_references"],r["reference_hz"],
                          r["draw_bearing_reference_hz"],r["draw_bearing_p99_ms"]),
                         ("incomplete",60,None,None,None))

    def test_host_time_is_distinct(self):
        original=self.generate(121,"alternate")
        rows=list(csv.reader(io.StringIO(original)))
        # Retiming model for parser test only, never a measured trace.
        for r in rows[1:]:
            r[2]=str(1_000_000_000_000 + int(r[0])*1_000_000_000//120)
        out=io.StringIO()
        csv.writer(out).writerows(rows)
        model=out.getvalue()
        host=self.measure(model,"host",0,1000)
        script=self.measure(model,"scripted",0,1000)
        self.assertEqual((host["reference_hz"],script["reference_hz"]),(120,60))
        actual=self.measure(original,"host",warm=0,window=86_400_000,code=3)
        self.assertIsNone(actual["reference_hz"])
        self.assertEqual(actual["host_observation_span_ns"],int(rows_orig_last(original))-int(rows_orig_first(original)))

    def test_strict_trace_input_and_zero_rows(self):
        rows=self.generate(4,"every").splitlines()
        for bad in (rows[0].replace("scripted_ns","host_monotonic_ns")+'\n',
                    '\n'.join([*rows[:2],*rows[3:]]),
                    '\n'.join([*rows[:3],rows[3].replace(",33333333,",",33333334,")] )):
            self.measure(bad,code=2)
        r=self.measure(rows[0]+'\n',code=3)
        self.assertEqual(r["status"],"empty")

    def test_invalid_cli(self):
        for args in (["0","every"], ["14","random"], ["-2","alternate"],["120001","every"]):
            self.assertEqual(sp.run([BIN,*args],capture_output=True).returncode,2)

def rows_orig_first(data): return data.splitlines()[1].split(",")[2]
def rows_orig_last(data): return data.splitlines()[-1].split(",")[2]

if __name__=="__main__":
    unittest.main()
