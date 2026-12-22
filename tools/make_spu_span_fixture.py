#!/usr/bin/env python3
"""Original SPU ELF: paint four bytes in a single 16-byte row without touching neighbouring bytes."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image
def fixture():
    # Source row 00 01 ... 0f, overwrite indices 5..8 only with a5.
    ri=lambda op,d,a,k:(op<<24)|((k&1023)<<14)|(a<<7)|d
    rr=lambda op,d,a,b:(op<<21)|(b<<14)|(a<<7)|d
    il=lambda d,k:0x40800000|((k&65535)<<7)|d
    ilh=lambda d,k:0x41800000|((k&65535)<<7)|d
    sel=lambda d,a,b,c:(8<<28)|(d<<21)|(b<<14)|(a<<7)|c
    words=[0x42010001,ri(0x34,3,1,0),il(4,5),ri(0x14,4,4,15),ri(0x0c,5,4,0),
           ilh(6,0xffff),rr(0x1dd,7,6,5),il(4,9),ri(0x4c,8,4,0),ri(0x0c,4,4,16),
           rr(0x1df,6,8,4),rr(0x0c1,7,7,6),ilh(8,0xa5a5),sel(3,3,8,7),0x2123]
    return image(words,bytes(range(16)))
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.parse_args().output.write_bytes(fixture())
