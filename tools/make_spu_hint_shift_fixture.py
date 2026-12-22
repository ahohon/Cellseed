#!/usr/bin/env python3
"""Cellseed original: test which 32-bit lanes survive a five-bit left/right round trip."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image

def fixture():
    # r3 is both the initial input and final predicate; no host or third-party routine.
    def word(op, rt, ra, rb):
        return op << 21 | (rb & 127) << 14 | ra << 7 | rt
    words = [
        0x42010001,                 # ila r1,0x200
        0x34000083,                 # lqd r3,0(r1)
        0x35900180,                 # hbrp encoded with ignored r3; RO=0
        word(0x201, 3, 0, 0),       # nop with false target r3
        word(0x07b, 4, 3, 5),       # shli r4,r3,5
        0x120007ff,                 # hbrr; its target is not an actual transfer
        word(0x079, 4, 4, -5),      # rotmi r4,r4,-5
        word(0x3c0, 3, 3, 4),       # ceq r3,r3,r4
        0x2123,
    ]
    return image(words, bytes.fromhex("01234567 deadbeef 88888888 07ffffff"))

if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.parse_args().output.write_bytes(fixture())
