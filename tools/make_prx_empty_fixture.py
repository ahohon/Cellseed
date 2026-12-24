#!/usr/bin/env python3
"""Build original plaintext PPC64 executables with validated empty PRX imports."""
import argparse
from pathlib import Path
import struct

START = 0x10000
CODE = 0x180
PARAM = 0x200
TEXT_SIZE = 0x240
DATA_OFF = 0x400
DATA_VA = 0x20000
PH = 64
PRX_PH = PH + 2 * 56


def image(version=2, compact=False, boundary=None):
    if version not in (2, 4) or (version == 4 and not compact):
        raise ValueError("supported own guest variants: v2 direct/compact, v4 compact")
    blob = bytearray(DATA_OFF + 0x40)
    def put(off, fmt, *values):
        struct.pack_into('>' + fmt, blob, off, *values)
    blob[:16] = b'\x7fELF\x02\x02\x01\x66'.ljust(16, b'\0')
    # No section table is needed by the runtime. All structures are described
    # by file-backed program headers. No import records, NIDs or slot bytes.
    put(16, 'HHIQQQIHHHHHH', 2, 21, 1, DATA_VA if compact else START + CODE,
        PH, 0, 0, 64, 56, 4 if compact else 3, 0, 0, 0)
    def ph(i, ty, flags, off, va, fs, ms, align):
        put(PH + i*56, 'IIQQQQQQ', ty, flags, off, va, va, fs, ms, align)
    ph(0, 1, 5, 0, START, TEXT_SIZE, TEXT_SIZE, 0x100)
    ph(1, 1, 6, DATA_OFF, DATA_VA, 0x40, 0x1000, 0x100)
    length = 40 if version == 2 else 64
    ph(2, 0x60000002, 0, PARAM, START + PARAM, length, length, 4)
    if compact:
        ph(3, 7, 4, DATA_OFF + 0x10, DATA_VA + 0x10, 4, 8, 4)
        put(DATA_OFF, '2I', START + CODE, DATA_VA + 0x20)
        put(DATA_OFF + 0x10, 'I', 0x2468ace0)
    point = START + PARAM if boundary is None else boundary
    # PSL1GHT v2's __libent/__libstub symbols coincide when the guest has
    # no imports or exports. The authored v4 variant uses its already
    # admitted baseline ABI (same 8 words and zero extension tail).
    put(PARAM, '10I', length, 0x1b434cec, version,
        0 if version == 2 else 0x00400001, point, point, point, point, 0x01010000, 0)
    # Guest executes actual getpid + virtual sleep; verifies both results,
    # then exits via real raw syscall. Never calls a PRX import or a host.
    words = [
        0x39600001, 0x44000002, 0x2c230001, 0x40820024,
        0x38600017, 0x3960008d, 0x44000002, 0x2c230000, 0x40820010,
        0x38600000, 0x39600003, 0x44000002,
        0x38600009, 0x39600003, 0x44000002,
    ]
    put(CODE, f'{len(words)}I', *words)
    return bytes(blob)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('output', type=Path)
    p.add_argument('--version', type=int, choices=(2, 4), default=2)
    p.add_argument('--compact', action='store_true')
    p.add_argument('--one-past', action='store_true')
    a = p.parse_args()
    if a.version == 4 and not a.compact:
        p.error('v4 requires --compact')
    a.output.write_bytes(image(a.version, a.compact, START + TEXT_SIZE if a.one_past else None))
