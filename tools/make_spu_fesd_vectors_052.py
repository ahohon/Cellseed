#!/usr/bin/env python3
"""Materialize deterministic owned FESD stimulus/expected rows from independent integer oracle."""
import argparse
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tests"))
from test_spu_fesd_052 import vectors

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    rows,accepted=vectors()
    assert len(rows)==34838 and accepted==28264
    args.output.write_bytes(("\n".join(rows)+"\n").encode("ascii"))

if __name__=="__main__":
    main()
