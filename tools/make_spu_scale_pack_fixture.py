#!/usr/bin/env python3
"""Cellseed original: unsigned per-lane power-of-two scales followed by one 128-bit packing shift."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image

def fixture():
    rr=lambda op,d,a,b:op<<21|b<<14|a<<7|d
    data=bytes.fromhex("12345678 5abcdef1 00000003 fedcba98 00000000 00000001 0000001f 00000020")
    words=[
        0x42010001,                  # ila r1,0x200
        0x34000082,                  # lqd r2,0(r1)
        0x34004083,                  # lqd r3,16(r1)
        rr(0x05b,2,2,3),             # shl r2,r2,r3: 0/1/31/32 in four individual words
        rr(0x1fb,3,2,4),             # shlqbii r3,r2,4: high nibble crosses word boundaries
        0x2123,
    ]
    return image(words,data)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
    p.parse_args().output.write_bytes(fixture())
