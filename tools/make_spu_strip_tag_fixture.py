#!/usr/bin/env python3
"""Original ELF: remove a five-byte tag in-place from a 16-byte binary record."""
import argparse
from pathlib import Path
from make_spu_pixel_fixture import image

def fixture():
    # LQA input; discard tag in-place; store the record, clear r3 then reload output.
    words = [0x30804003, (0x1ff << 21) | (5 << 14) | (3 << 7) | 3, 0x20804203, 0x40800003, 0x30804203, 0x2123]
    data = b"TILE:" + bytes.fromhex("00 ff 13 80 24 68 ac e0 5a c3 99") + b"\xad" * 16
    return image(words, data)

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.parse_args().output.write_bytes(fixture())
