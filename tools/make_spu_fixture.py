#!/usr/bin/env python3
"""Build a small, original plaintext SPU ELF32 image without a guest toolchain."""
import argparse
import struct
from pathlib import Path


def spu_image() -> bytes:
    # Nonzero entry skips the first word. Only the e_entry-target sequence runs.
    words = (
        0x6B814203,  # unsupported DFMA marker at text base; not a NOP
        0x42010001,  # ila $1,0x200
        0x34000083,  # lqd $3,0($1)     initial data
        0x1C014183,  # ai $3,$3,5
        0x34004084,  # lqd $4,16($1)    BSS
        0x18010183,  # a $3,$3,$4       BSS must be zero
        0x24004083,  # stqd $3,16($1)   write the result into BSS
        0x00002123,  # stop 0x2123
    )
    text = struct.pack(f">{len(words)}I", *words)
    data = struct.pack(">IIII", 7, 8, 9, 10)
    ident = b"\x7fELF\x01\x02\x01".ljust(16, b"\0")
    header = ident + struct.pack(
        ">HHIIIIIHHHHHH", 2, 23, 1, 0x104, 52, 0, 0, 52, 32, 2, 0, 0, 0
    )
    text_phdr = struct.pack(">IIIIIIII", 1, 0x100, 0x100, 0x100, len(text), len(text), 5, 16)
    data_phdr = struct.pack(">IIIIIIII", 1, 0x200, 0x200, 0x200, len(data), 32, 6, 16)
    return ((header + text_phdr + data_phdr).ljust(0x100, b"\0") + text).ljust(0x200, b"\0") + data


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_bytes(spu_image())


if __name__ == "__main__":
    main()

