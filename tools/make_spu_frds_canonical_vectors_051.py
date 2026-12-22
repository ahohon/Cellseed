#!/usr/bin/env python3
"""Materialize deterministic owned FRDS canonical stimulus/expected rows from independent integer oracle."""
import argparse
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tests"))
from test_spu_frds_canonical_051 import vectors

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    rows,accepted=vectors()
    assert len(rows)==10198 and accepted==4706
    args.output.write_bytes(("\n".join(rows)+"\n").encode("ascii"))

if __name__=="__main__":
    main()
