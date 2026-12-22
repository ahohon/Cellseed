#!/usr/bin/env python3
"""Original SPU ELF32: replace keyed color bytes, then permute channels."""
import argparse
import struct
from pathlib import Path


def image(words, data):
    text = struct.pack(f">{len(words)}I", *words)
    text += bytes((-len(text)) % 16)  # Cellseed requires a 16-byte-aligned PT_LOAD size.
    assert 0 < len(text) <= 0x100 and 0 < len(data) <= 0x100
    ident = b"\x7fELF\x01\x02\x01".ljust(16, b"\0")
    head = ident + struct.pack(">HHIIIIIHHHHHH", 2, 23, 1, 0x100, 52, 0, 0, 52, 32, 2, 0, 0, 0)
    ph = lambda a, n, f: struct.pack(">8I", 1, a, a, a, n, n, f, 16)
    return ((head + ph(0x100, len(text), 5) + ph(0x200, len(data), 6)).ljust(0x100, b"\0") + text).ljust(0x200, b"\0") + data


def pixel_image():
    foreground = bytes.fromhex("ff2244ff 007fff01 deadbeef ff0022ff")
    background = bytes.fromhex("10203040 50607080 90a0b0c0 d0e0f001")
    controls = bytes.fromhex("02010003 06050407 0a09080b 0e0d0c0f")
    # rt,ra,rb,rc (RRR) encodes opcode:RT:RB:RA:RC (4:7:7:7:7).
    words = [
        0x42010001, # ila $1,0x200
        0x34000082, # lqd $2,0($1)       foreground RGBA
        0x34004083, # lqd $3,16($1)      background RGBA
        0x34008084, # lqd $4,32($1)      shuffle control
        0x7effc105, # ceqbi $5,$2,-1     keyed byte = 255
        0x8060c105, # selb $3,$2,$3,$5   replace just keyed bytes
        0xb060c184, # shufb $3,$3,$3,$4  swizzle RGBA -> BGRA
        0x00002123, # stop 0x2123
    ]
    return image(words, foreground + background + controls)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.parse_args().output.write_bytes(pixel_image())
