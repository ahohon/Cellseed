#!/usr/bin/env python3
"""Cellseed original. Flag lanes A>B unsigned, or A exceeds unsigned(sign-extend(-2))."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image

def fixture():
    rr=lambda op,d,a,b:op<<21|b<<14|a<<7|d
    data=bytes.fromhex("ffffffff 80000000 7fffffff 0000002a ffffffff 7fffffff 80000000 0000002a")
    words=[
        0x42010001,                  # ila r1,0x200
        0x34000082,                  # lqd r2,0(r1)
        0x34004083,                  # lqd r3,16(r1)
        rr(0x2c0,4,2,3),             # clgt r4,r2,r3
        0x5c000000 | 1022<<14 | 2<<7 | 5,  # clgti r5,r2,-2
        rr(0x041,3,4,5),             # or r3,r4,r5
        0x2123,
    ]
    return image(words,data)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
    p.parse_args().output.write_bytes(fixture())
