#!/usr/bin/env python3
"""A local fixture using the incoming ABI stack for both TTY data and count."""
from pathlib import Path
import argparse
import struct
from make_cell_thread_fixture import v4_image


def image():
    # r1 is supplied by the emulator. Store three text bytes into its caller
    # area, write them to the TTY and verify the u32 count on the same stack.
    words = []
    for pos, byte in enumerate(b'OK\n', 64):
        words.extend((0x38e00000 | byte, 0x98e10000 | pos))  # li r7,byte; stb r7,pos(r1)
    words.extend((0x38600001,0x38810040,0x38a00003,0x38c10050,0x39600193,0x44000002,
                  0x80610050,0x3863fffd,0x39600003,0x44000002))
    buf=bytearray(v4_image())
    struct.pack_into('>'+str(len(words))+'I',buf,0x800,*words)
    return bytes(buf)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.parse_args().output.write_bytes(image())
