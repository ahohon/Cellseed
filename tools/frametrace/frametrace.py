#!/usr/bin/env python3
"""Offline per-frame timing analysis. Python 3.9+, no dependencies.

Input must be one contiguous scene and one timing source. No source asserts that
the emulator ran a particular game. Guest timestamps must be HOST monotonic ns.
"""
import argparse
import csv
from dataclasses import dataclass, field
import json
from pathlib import Path
import re
import sys

NS_PER_S = 1_000_000_000
NS_PER_MS = 1_000_000
MAX_ROWS = 2_000_000
PROFILES = ("guest", "presentmon", "synthetic")


class TraceError(ValueError):
    pass


@dataclass
class Capture:
    kind: str
    intervals: list = field(default_factory=list)
    rows: int = 0
    selected: int = 0
    unavailable: int = 0
    stream: tuple = ()
    column: str = ""
    has_draw_flags: bool = False


def integer(raw, label):
    if not re.fullmatch(r"[0-9]{1,20}", raw):
        raise TraceError(f"invalid {label}: {raw[:40]!r}")
    return int(raw)


def milliseconds(raw):
    # Reject unit guessing, infinities, locale-dependent numerals and implicit rounding.
    matched = re.fullmatch(r"([0-9]{1,12})(?:\.([0-9]{1,6})0*)?", raw)
    if not matched:
        raise TraceError(f"invalid milliseconds (up to nanosecond precision): {raw[:40]!r}")
    whole, fractional = matched.groups()
    ns = int(whole) * NS_PER_MS + int((fractional or "").ljust(6, "0"))
    if ns <= 0:
        raise TraceError("non-positive interval; no rows silently discarded")
    return ns


def read_trace(src, kind, pid=None, chain=None, on_guest=None):
    if kind not in PROFILES:
        raise TraceError("unknown source format")
    if kind != "presentmon" and (pid is not None or chain is not None):
        raise TraceError("stream filters apply only to PresentMon")
    capture = Capture(kind)
    rows = csv.reader(src, strict=True)
    names = next(rows, [])
    if not names or any(not name for name in names) or len(set(names)) != len(names):
        raise TraceError("missing, empty or duplicate CSV header")
    if kind == "guest":
        need = ["frame_id", "host_monotonic_ns"]
        capture.column = "host_monotonic_ns"
        capture.has_draw_flags = "draw_since_previous_flip" in names
        if capture.has_draw_flags:
            need.append("draw_since_previous_flip")
    elif kind == "synthetic":
        need = ["frame_ms"]
        capture.column = "frame_ms"
    else:
        supported = [k for k in ("DisplayedTime", "MsBetweenDisplayChange") if k in names]
        if len(supported) != 1:
            raise TraceError("need exactly one supported display metric: DisplayedTime or MsBetweenDisplayChange")
        capture.column = supported[0]
        need = ["ProcessID", "SwapChainAddress", capture.column]
    missing = [k for k in need if k not in names]
    if missing:
        raise TraceError("missing required columns: " + ", ".join(missing))
    index = {k: names.index(k) for k in need}
    previous = None
    for row in rows:
        capture.rows += 1
        if capture.rows > MAX_ROWS:
            raise TraceError(f"capture too large (limit {MAX_ROWS} rows)")
        if len(row) != len(names):
            raise TraceError(f"line {rows.line_num}: incomplete or oversized CSV row")
        def get(key):
            return row[index[key]].strip()
        try:
            if kind == "presentmon":
                stream = (get("ProcessID"), get("SwapChainAddress").lower())
                if not all(stream):
                    raise TraceError("missing process or swap-chain identity")
                if pid is not None and stream[0] != pid:
                    continue
                if chain is not None and stream[1] != chain.lower():
                    continue
                if capture.stream and stream != capture.stream:
                    raise TraceError("mixed streams: select a single --pid and --swapchain")
                capture.stream = stream
            capture.selected += 1
            if kind == "guest":
                event = (integer(get("frame_id"), "frame_id"),
                         integer(get("host_monotonic_ns"), "host_monotonic_ns"))
                if previous is not None:
                    if event[0] != previous[0] + 1:
                        raise TraceError("nonconsecutive frame_id (gap, duplicate or reordered event)")
                    interval = event[1] - previous[1]
                    if interval <= 0:
                        raise TraceError("timestamps must strictly increase")
                    if on_guest is None:
                        capture.intervals.append(interval)
                flag = None
                if capture.has_draw_flags:
                    raw = get("draw_since_previous_flip")
                    if raw not in ("0", "1"):
                        raise TraceError("draw_since_previous_flip must be 0 or 1")
                    flag = raw == "1"
                if on_guest is not None:
                    on_guest(event[1], flag)
                previous = event
            else:
                value = get(capture.column)
                if kind == "presentmon" and value.lower() in ("na", "nan"):
                    capture.unavailable += 1
                    continue
                capture.intervals.append(milliseconds(value))
        except TraceError as exc:
            raise TraceError(f"line {rows.line_num}: {exc}") from exc
    if not capture.intervals and on_guest is None:
        raise TraceError("no valid intervals (guest timestamps need at least two events)")
    return capture


def summary(c):
    values = sorted(c.intervals)
    n = len(values)
    total = sum(values)
    # P99 nearest rank; slowest 1% uses ceil(n/100), at least one frame.
    tail_n = (n + 99) // 100
    def percentile(p):
        return values[(p*n + 99)//100 - 1] / NS_PER_MS
    def over(extra_ns=0):
        return sum(60 * (v - extra_ns) > NS_PER_S for v in values)
    strict, tolerant = over(), over(500_000)
    return {
        "schema_version": 1,
        "source": c.kind,
        "scope": {"guest": "guest-flip cadence, not proof of game identity or correct output",
                  "presentmon": "host display cadence, not guest FPS",
                  "synthetic": "SYNTHETIC TEST DATA, NOT GAMEPLAY"}[c.kind],
        "metric": c.column,
        "stream": {"pid": c.stream[0], "swapchain": c.stream[1]} if c.stream else None,
        "csv_rows": c.rows, "selected_rows": c.selected,
        "display_duration_unavailable_rows": c.unavailable,
        "intervals": n, "sampled_seconds": total / NS_PER_S,
        "mean_fps": n * NS_PER_S / total, "mean_ms": total / n / NS_PER_MS,
        "p50_ms": percentile(50), "p95_ms": percentile(95), "p99_ms": percentile(99),
        "max_ms": values[-1] / NS_PER_MS,
        "one_pct_low_fps": tail_n * NS_PER_S / sum(values[-tail_n:]),
        "slowest_one_pct_count": tail_n,
        "over_60hz_budget_count": strict, "over_60hz_budget_pct": 100 * strict / n,
        "over_budget_plus_0_5ms_count": tolerant, "over_budget_plus_0_5ms_pct": 100 * tolerant / n,
    }


def guest_window(src, warmup_ms, sample_ms):
    """Report guest-flip cadence using host monotonic timestamps."""
    return fixed_event_window(lambda accept: read_trace(src, "guest", on_guest=accept),
                              warmup_ms, sample_ms)


def fixed_event_window(read_events, warmup_ms, sample_ms):
    """Common fixed-window arithmetic; readers own source/clock truth and validation."""
    if type(warmup_ms) is not int or type(sample_ms) is not int or not (
            0 <= warmup_ms <= 86_400_000 and 1 <= sample_ms <= 86_400_000):
        raise TraceError("window requires integer milliseconds from 0 to one day (sample > 0)")

    lower = upper = last_observed = previous_draw = None
    flips = draw_flips = 0
    gaps = []

    def accept(timestamp, has_draw):
        nonlocal lower, upper, last_observed, flips, draw_flips, previous_draw
        if lower is None:
            lower = timestamp + warmup_ms * NS_PER_MS
            upper = lower + sample_ms * NS_PER_MS
        last_observed = timestamp
        if lower <= timestamp < upper:
            flips += 1
            if has_draw:
                draw_flips += 1
                if previous_draw is not None:
                    gaps.append(timestamp - previous_draw)
                previous_draw = timestamp

    capture = read_events(accept)
    complete = last_observed is not None and last_observed >= upper
    gaps.sort()
    measured_draw = complete and capture.has_draw_flags

    def draw_percentile(percent):
        if not measured_draw or not gaps:
            return None
        return gaps[(percent * len(gaps) + 99) // 100 - 1] / NS_PER_MS

    return {
        "schema_version": 1, "source": "guest-window",
        "scope": "guest event cadence only; a draw does not imply a changed or displayed image",
        "status": "complete" if complete else ("incomplete" if last_observed is not None else "empty"),
        "warmup_ms": warmup_ms, "sample_ms": sample_ms,
        "draw_annotation_present": capture.has_draw_flags,
        "trace_rows": capture.rows, "observed_flips_in_window": flips,
        "observed_draw_bearing_flips_in_window": draw_flips if capture.has_draw_flags else None,
        "guest_flip_hz": flips * 1000 / sample_ms if complete else None,
        "draw_bearing_flip_hz": draw_flips * 1000 / sample_ms if measured_draw else None,
        "draw_bearing_interval_count": len(gaps) if measured_draw else None,
        "draw_bearing_p50_ms": draw_percentile(50), "draw_bearing_p95_ms": draw_percentile(95),
        "draw_bearing_p99_ms": draw_percentile(99),
        "draw_interval_budgets": [
            {
                "target_hz": rate, "budget_ms": 1000 / rate,
                "intervals_over_budget": (
                    sum(delta * rate > NS_PER_S for delta in gaps)
                    if measured_draw and gaps else None),
            } for rate in (30, 60)
        ],
    }


def main(args=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", choices=(*PROFILES, "guest-window"))
    p.add_argument("csv", type=Path)
    p.add_argument("--pid", help="PresentMon ProcessID, as written in the CSV")
    p.add_argument("--swapchain", help="PresentMon SwapChainAddress, as written in the CSV")
    p.add_argument("--warmup-ms", type=int, help="guest-window warmup from first flip (default 0)")
    p.add_argument("--sample-ms", type=int, help="guest-window report duration; required in that mode")
    ns = p.parse_args(args)
    try:
        with ns.csv.open(encoding="utf-8-sig", newline="") as src:
            if ns.source == "guest-window":
                if ns.pid is not None or ns.swapchain is not None or ns.sample_ms is None:
                    raise TraceError("guest-window needs --sample-ms and no host-stream filters")
                result = guest_window(src, ns.warmup_ms or 0, ns.sample_ms)
            else:
                if ns.warmup_ms is not None or ns.sample_ms is not None:
                    raise TraceError("time windows apply only to guest-window")
                result = summary(read_trace(src, ns.source, ns.pid, ns.swapchain))
    except (OSError, UnicodeError, csv.Error, TraceError) as exc:
        print(f"frametrace: {exc}", file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2, allow_nan=False))
    return 3 if ns.source == "guest-window" and result["status"] != "complete" else 0


if __name__ == "__main__":
    sys.exit(main())
