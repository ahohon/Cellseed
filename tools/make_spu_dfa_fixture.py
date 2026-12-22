#!/usr/bin/env python3
"""Cellseed original standalone record that stores a two-slot sum and returns its FPSCR snapshot."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image

def fixture():
    # Both slices use default nearest-even. In slice 0, an even tie stays at 1.
    # In slice 1, adding a second copy of 1 is exact. Only slice 0 sets INX.
    rr=lambda op,d,a=0,b=0:(op<<21)|(b<<14)|(a<<7)|d
    data=bytes.fromhex("3ff0000000000000 3ff0000000000000 3ca0000000000000 3ff0000000000000")+bytes(16)
    return image([0x40800007,rr(0x3ba,9,7),0x30804005,0x30804206,rr(0x2cc,5,5,6),
                  0x20804405,rr(0x398,3),0x2123],data)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
    p.parse_args().output.write_bytes(fixture())
