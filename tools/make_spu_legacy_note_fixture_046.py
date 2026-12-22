#!/usr/bin/env python3
"""Generate original owned ELF32 SPU fixtures with strict/legacy note variants."""
import argparse
import struct
from pathlib import Path
from make_spu_fixture import spu_image

def image(mode):
    raw = bytearray(spu_image())
    if mode == "plain":
        return bytes(raw)
    if mode == "malformed-program-note":
        struct.pack_into(">I", raw, 84, 4)
        return bytes(raw)
    note, sh = len(raw), 0x250
    assert note == 0x210
    raw.extend(struct.pack(">III", 8, 32, 1) + b"SPUNAME\0" + b"0123456789ABCDEFGHIJKLMNOPQRSTUV")
    raw.extend(bytes(sh - len(raw)))
    raw.extend(bytes(80))
    struct.pack_into(">I", raw, 32, sh)
    struct.pack_into(">H", raw, 44, 3)
    struct.pack_into(">HHH", raw, 46, 40, 2, 0)
    struct.pack_into(">IIIIIIII", raw, 116, 4, note, 0, 0, 52, 52, 4, 16)
    struct.pack_into(">IIIIIIIIII", raw, sh + 40, 0, 7, 0, 0, note, 52, 0, 0, 16, 0)
    if mode == "invalid-byte":
        raw[note + 21] = 0xff
    return bytes(raw)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--mode", choices=("plain", "malformed-program-note", "legacy", "invalid-byte"), default="plain")
    args = parser.parse_args()
    args.output.write_bytes(image(args.mode))

if __name__ == "__main__":
    main()
