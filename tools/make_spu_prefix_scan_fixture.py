#!/usr/bin/env python3
"""Cellseed original: first zero byte at or after offset 4 inside one sixteen-byte row."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image

def fixture():
    rr=lambda op,d,a,b=0:op<<21|b<<14|a<<7|d
    data=bytes.fromhex("00010003 107f5531 80feca00 bb00cc11")
    words=[
        0x42010001,                  # ila r1,0x200
        0x34000082,                  # lqd r2,0(r1)
        0x7e000102,                  # ceqbi r2,r2,0
        rr(0x1b2,3,2),               # gbb r3,r2: pack the predicate bits
        0x42000000|(65535<<7)|4,    # ila r4,65535
        0x40800000|((65536-4)<<7)|5, # il r5,-4
        rr(0x05a,4,4,5),             # rotma r4,r4,r5: mask off the first four bytes
        rr(0x0c1,3,3,4),             # and r3,r3,r4
        rr(0x2a5,3,3),               # clz r3,r3: leading zeros of masked preferred word
        0x1c000000 | ((1024-20)<<14) | (3<<7) |3, # ai: remove 16 high bits plus offset 4
        0x2123,
    ]
    return image(words,data)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
    p.parse_args().output.write_bytes(fixture())
