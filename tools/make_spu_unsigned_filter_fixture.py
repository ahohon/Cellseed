#!/usr/bin/env python3
"""Cellseed original: pack permitted A>B byte comparisons, removing the final four positions."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image

def fixture():
    rr=lambda op,d,a,b:op<<21|b<<14|a<<7|d
    data=bytes.fromhex("ff807f00 80860a03 aa102030 40506070 fe7f8000 80850a04 a9111f30 3f50616f")
    words=[
        0x42010001,                  # ila r1,0x200
        0x34000082,                  # lqd r2,0(r1)
        0x34004083,                  # lqd r3,16(r1)
        rr(0x2d0,4,2,3),             # clgtb: signed-char interpretation would differ
        rr(0x1b2,4,4,0),             # gbb: pack comparison results
        rr(0x049,5,4,4),             # nor: invert, so 1 = comparison failed
        0x42000000|(0x7f7f<<7)|6,   # permitted positions, ignoring two flagged channels
        rr(0x2c1,3,6,5),             # andc: keep permitted positions that did not fail
        0x40800000|((65536-4)<<7)|7,
        rr(0x059,3,3,7),             # rotm: remove final four comparison bits
        0x2123,
    ]
    return image(words,data)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
    p.parse_args().output.write_bytes(fixture())
