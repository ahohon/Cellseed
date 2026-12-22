#!/usr/bin/env python3
"""Measure a Cellseed reference workload. Reference writes are NOT display flips."""
import argparse
import csv
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "frametrace"))
import frametrace as ft

FIELDS = ["reference_id", "scripted_ns", "host_elapsed_ns",
          "successful_draws_since_reference", "rejected_draws_since_reference", "changed_reference_pixels"]


def report(source, clock, warmup_ms, sample_ms):
    if clock not in ("scripted", "host"):
        raise ft.TraceError("select either scripted or host clock")
    first = last = start = None
    successful = rejected = changes = 0

    def read(accept):
        nonlocal first, last, start, successful, rejected, changes
        reader = csv.reader(source, strict=True)
        if next(reader, None) != FIELDS:
            raise ft.TraceError("not a reference workload trace (wrong header)")
        capture = ft.Capture("reference", has_draw_flags=True)
        for row in reader:
            if len(row) != len(FIELDS) or capture.rows >= 120_000:
                raise ft.TraceError(f"line {reader.line_num}: invalid width or record limit")
            i, scripted, host, draws, fails, changed = [ft.integer(s, k) for s, k in zip(row, FIELDS)]
            if i != capture.rows or scripted != i * ft.NS_PER_S // 60:
                raise ft.TraceError(f"line {reader.line_num}: wrong id or reference schedule")
            if last is not None and host < last:
                raise ft.TraceError(f"line {reader.line_num}: host clock regressed")
            if (draws + fails > 2 or (i == 0 and (draws or fails)) or
                    changed > 1 or (changed and not draws)):
                raise ft.TraceError(f"line {reader.line_num}: invalid draw count")
            timestamp = scripted if clock == "scripted" else host
            if first is None:
                first, start = host, timestamp + warmup_ms * ft.NS_PER_MS
            if start <= timestamp < start + sample_ms * ft.NS_PER_MS:
                successful += draws
                rejected += fails
                changes += changed
            last = host
            accept(timestamp, draws > 0)
            capture.rows += 1
        return capture

    common = ft.fixed_event_window(read, warmup_ms, sample_ms)
    return {
        "source": "synthetic-reference-workload", "schema_version": 1,
        "clock": clock, "scope": ("assigned 60 Hz script timeline; NOT measured FPS"
                                  if clock == "scripted" else
                                  "measured host replay time, unpaced tiny workload; NOT gameplay or display FPS"),
        "status": common["status"], "warmup_ms": warmup_ms, "sample_ms": sample_ms,
        "trace_rows": common["trace_rows"], "host_observation_span_ns": None if first is None else last-first,
        "observed_references": common["observed_flips_in_window"],
        "observed_draw_bearing_references": common["observed_draw_bearing_flips_in_window"],
        "observed_successful_draws": successful, "observed_rejected_draws": rejected,
        "observed_reference_image_changes": changes,
        "reference_hz": common["guest_flip_hz"], "draw_bearing_reference_hz": common["draw_bearing_flip_hz"],
        "draw_bearing_interval_count": common["draw_bearing_interval_count"],
        "draw_bearing_p99_ms": common["draw_bearing_p99_ms"], "draw_interval_budgets": common["draw_interval_budgets"],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--clock", required=True, choices=["scripted", "host"])
    parser.add_argument("--warmup-ms", type=int, default=0)
    parser.add_argument("--sample-ms", type=int, required=True)
    opt = parser.parse_args()
    try:
        with opt.csv.open(encoding="utf-8-sig", newline="") as src:
            result = report(src, opt.clock, opt.warmup_ms, opt.sample_ms)
    except (OSError, UnicodeError, csv.Error, ft.TraceError) as error:
        print(f"reference-report: {error}", file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2, allow_nan=False))
    return 0 if result["status"] == "complete" else 3


if __name__ == "__main__":
    sys.exit(main())
