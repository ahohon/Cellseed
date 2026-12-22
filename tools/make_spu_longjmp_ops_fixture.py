#!/usr/bin/env python3
"""Original standalone SPU rotation/boolean mask sample, not the Newlib test program."""
import argparse,struct
from pathlib import Path
from make_spu_pixel_fixture import image
def fixture():
    # Rotate left one word, set the upper word bits, subtract against comparison
    # targets, keep byte positions selected from the words whose difference is -1.
    rr=lambda op,d,a,b: (op<<21)|(b<<14)|(a<<7)|d
    ri=lambda op,d,a,k: (op<<24)|((k&1023)<<14)|(a<<7)|d
    words=[0x42010001,ri(0x34,4,1,0),rr(0x1fc,4,4,4),ri(0x04,4,4,-512),
           ri(0x34,6,1,1),rr(0x040,6,4,6),ri(0x7c,6,6,-1),
           0x32800000|(0xa596<<7)|7,rr(0x0c1,3,6,7),0x2123]
    payload=struct.pack('>8I',0x11220002,0x44330017,0x765432ff,0x373f0abc,
                        0xfffffe16,0,0xfffffebb,0xffffff00)
    return image(words,payload)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.parse_args().output.write_bytes(fixture())
