#!/usr/bin/env python3
"""Cellseed original: move row bytes [1,9) to [4,12) with overlap, preserve all other bytes."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image

def fixture():
    rr=lambda op,d,a,b:op<<21|b<<14|a<<7|d
    lqd=lambda d,k:0x34000000|k<<14|1<<7|d
    words=[
        0x42010001,                  # ila r1,0x200
        lqd(2,0),                    # Original 16-byte row, not overwritten before load.
        lqd(5,1),                    # First four bytes must remain intact.
        lqd(6,2),                    # Final four bytes are outside the permitted extent.
        rr(0x2c9,5,5,6),             # orc: keep prefix OR complement of through-end mask.
        rr(0x1fc,4,2,13),            # rotqbyi: relocated source in candidate middle bytes.
        (8<<28)|(3<<21)|(2<<14)|(4<<7)|5, # selb r3,r4,r2,r5
        0x24000083,                  # stqd r3,0(r1)
        lqd(3,0),                    # Reload to demonstrate stored 16-byte state.
        0x2123,
    ]
    return image(words,bytes(range(16))+b'\xff'*4+bytes(12)+b'\xff'*12+bytes(4))

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
    p.parse_args().output.write_bytes(fixture())
