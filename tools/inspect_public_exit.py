#!/usr/bin/env python3
"""Read-only inspection of the exit-time syscall in six pinned PS3 CPU fixtures."""
import argparse
import hashlib
import struct
from pathlib import Path
from verify_public_cpu_open import identify

# Symbol start addresses from the original, hash-pinned ELF symbol tables.
EXIT = {
    'ppu_branch': (0x14b7c, 0x1026c, 0x147b8, 0x21070, 0x15018),
    'ppu_integer_compare': (0x11b50, 0x1026c, 0x1178c, 0x1e044, 0x11fec),
    'ppu_integer_shift': (0x11ce0, 0x1026c, 0x1191c, 0x1e1d4, 0x1217c),
    'ppu_integer_logical': (0x129d0, 0x1026c, 0x1260c, 0x1eec4, 0x12e6c),
    'ppu_integer_rotate': (0x166c8, 0x1026c, 0x16304, 0x22bbc, 0x16b64),
    'ppu_integer_arithmetic': (0x13a24, 0x1026c, 0x13660, 0x1ff18, 0x13ec0),
}


def inspect(path):
    ident, pinned = identify(path)
    raw = path.read_bytes()
    if len(raw) != pinned[0] or hashlib.sha256(raw).hexdigest() != pinned[1]:
        raise ValueError('input changed after pinned identification')
    start, *targets = EXIT[ident]
    if raw[:7] != b'\x7fELF\x02\x02\x01':
        raise ValueError('not a big-endian ELF64')
    phoff, = struct.unpack_from('>Q', raw, 32)
    entsize, count = struct.unpack_from('>HH', raw, 54)
    words = None
    for i in range(count):
        kind, flags, offset, va, _, filesz, _, _ = struct.unpack_from('>IIQQQQQQ', raw, phoff + entsize*i)
        if kind == 1 and flags & 1 and va <= start and start + 72 <= va + filesz:
            if words is not None:
                raise ValueError('ambiguous executable segment')
            words = struct.unpack_from('>18I', raw, offset + start - va)
    if words is None:
        raise ValueError('exit range not in an executable segment')
    if words[4:9] != (0x7c7d1b78, 0x38800000, 0x38600001, 0x396003dc, 0x44000002):
        raise ValueError('unexpected exit syscall sequence')
    found = []
    for i in (9, 11, 13, 16):
        word = words[i]
        if word >> 26 != 18 or word & 3 != 1:
            raise ValueError('expected relative branch with link')
        imm = word & 0x03fffffc
        if imm & 0x02000000:
            imm -= 0x04000000
        found.append(start + i * 4 + imm)
    if found != targets:
        raise ValueError('unexpected exit branch target')
    print(f'{ident}: .exit+0x20 at {start+32:#x}, syscall 988, r3=1 r4=0; original status saved in r29')
    for name, addr in zip(('__exit_user_prx_modules','__call_functions_registered_with_atexit','__fini','_Exit'), found):
        print(f'  static next call: {name} @ {addr:#x}')
    print('  No syscall semantics inferred. No instruction executed or modified.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('elf', nargs='+', type=Path)
    args = parser.parse_args()
    try:
        for path in args.elf:
            inspect(path)
    except (OSError, ValueError, struct.error) as error:
        parser.exit(1, f'exit inspection: {error}\n')
