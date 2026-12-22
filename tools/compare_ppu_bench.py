#!/usr/bin/env python3
"""Alternate two checked builds and compare synthetic CPU throughput, not FPS."""
import argparse
import json
import statistics
import subprocess
from pathlib import Path


def run(binary, workload, iterations):
    result = subprocess.run(
        [str(binary.resolve()), workload, str(iterations)],
        check=True, capture_output=True, text=True, timeout=600
    )
    observation = json.loads(result.stdout)
    if observation["elapsed_ns"] <= 0 or observation["workload"] != workload or observation["iterations"] != iterations:
        raise ValueError(f"{binary} returned invalid observation")
    return observation


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--pairs", type=int, default=7)
    parser.add_argument("--start-with", choices=["baseline", "candidate"], default="baseline")
    parser.add_argument("--compute", type=int, default=25_000_000)
    parser.add_argument("--memory", type=int, default=7_000_000)
    args = parser.parse_args()
    if args.pairs < 3 or args.pairs > 30 or min(args.compute, args.memory) < 1:
        parser.error("use 3 to 30 pairs and positive iteration counts")
    builds = {"baseline": args.baseline, "candidate": args.candidate}
    all_pairs = []
    summaries = []
    for workload, iterations in [("compute", args.compute), ("memory", args.memory)]:
        expected = None
        rows = []
        for pair in range(args.pairs):
            baseline_first = (pair % 2 == 0) == (args.start_with == "baseline")
            order = ("baseline", "candidate") if baseline_first else ("candidate", "baseline")
            row = {"workload": workload, "pair": pair + 1, "order": order}
            for label in order:
                obs = run(builds[label], workload, iterations)
                # Cross-check actual output fields on every execution, not only on the first pair.
                state = (obs["retired"], obs["state"])
                if expected is not None and state != expected:
                    raise RuntimeError(f"mismatched {workload} state in pair {pair + 1}: {state} != {expected}")
                expected = state
                row[label] = obs
            rows.append(row)
        all_pairs.extend(rows)
        med = {label: statistics.median(row[label]["retired"] * 1000 / row[label]["elapsed_ns"]
                                        for row in rows) for label in builds}
        summaries.append({
            "workload": workload,
            "iterations": iterations,
            "median_baseline_guest_mips": med["baseline"],
            "median_candidate_guest_mips": med["candidate"],
            "ratio_of_medians": med["candidate"] / med["baseline"],
            "median_paired_ratio": statistics.median(row["baseline"]["elapsed_ns"] / row["candidate"]["elapsed_ns"]
                                                       for row in rows),
            "candidate_faster_pairs": sum(row["candidate"]["elapsed_ns"] < row["baseline"]["elapsed_ns"] for row in rows),
        })
    print(json.dumps({"scope": "synthetic guest instruction throughput; not FPS", "summaries": summaries,
                      "observations": all_pairs}, indent=2))


if __name__ == "__main__":
    main()

