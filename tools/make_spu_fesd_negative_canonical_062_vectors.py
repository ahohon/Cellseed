#!/usr/bin/env python3
"""Materialize deterministic owned FESD negative_canonical_062 rows from independent oracle."""
import argparse,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tests"))
from test_spu_fesd_negative_canonical_062 import vectors
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path);args=p.parse_args()
    rows,accepted=vectors();assert (len(rows),accepted)==(91835,16152)
    args.output.write_bytes(("\n".join(rows)+"\n").encode("ascii"))
