#!/usr/bin/env python3
"""Build original, plaintext PPC64 ELF fixtures; no guest SDK needed."""
import argparse
import struct
from pathlib import Path


# Keep the fixture hand-assembled and reproducible. These are tiny originals.
_PROGRAMS = {
    # li r3,40; addi r3,r3,2; sc (raw harness)
    "sum": (0x38600028, 0x38630002, 0x44000002),
    # syscall 1; subtract the demo PID; syscall 3; unreachable marker
    "lv2-exit": (0x39600001, 0x44000002, 0x3863FFFF, 0x39600003, 0x44000002, 0x38600063),
    # Sleep(1s); Usleep(23us); GetCurrentTime(&sec,&nsec); read both u64s
    # from .bss and exit nonzero unless both values match.
    "lv2-clock": (
        0x38600001, 0x3960008e, 0x44000002,
        0x38600017, 0x3960008d, 0x44000002,
        0x38602000, 0x38802008, 0x39600091, 0x44000002,
        0xe8a02000, 0xe8c02008,  # ld r5,0x2000(0); ld r6,0x2008(0)
        0x2c250001, 0x40820014,  # cmpdi r5,1; bne fail
        0x2c2659d8, 0x4082000c,  # cmpdi r6,23000; bne fail
        0x38600000, 0x48000008,  # li r3,0; b exit
        0x38600009,              # fail: li r3,9
        0x39600003, 0x44000002,  # exit: li r11,3; sc
    ),
    # syscall 1234; unreachable exit
    "lv2-unknown": (0x396004D2, 0x44000002, 0x39600003, 0x44000002),
    # process exit with signed status -2
    "lv2-nonzero": (0x3860FFFE, 0x39600003, 0x44000002),
}


def _heap_program(kind):
    """Original guest self-check: the CLI does not know the expected result."""
    words, failures = [], []
    def check(reg, n):
        words.append(0x2c000000 | reg << 16 | n)  # cmpwi reg,n
        failures.append(len(words))
        words.append(0)  # bne fail (resolved below)
    out = 0x1000 if kind == "readonly" else 0x2000
    words += [0x3c600001, 0x38800200, 0x38a00000 | out, 0x3960015c, 0x44000002]
    if kind == "readonly":
        # Compare the signed error's low 32 bits to CELL_EFAULT.
        words += [0x6c688001, 0x6908000d]  # xoris r8,r3,0x8001; xori r8,r8,13
        check(8, 0)
    else:
        check(3, 0)
        words += [0x80c02000, 0x3ce60001]  # lwz r6,out; addis r7,r6,1 (end)
        words += [0x39001234, 0x91060000, 0x81060000]  # stw/lwz start
        check(8, 0x1234)
        words += [0x39005678, 0x9107fffc, 0x8107fffc]  # stw/lwz last word
        check(8, 0x5678)
        words += [0x38660000, 0x3960015d, 0x44000002]  # free(r6)
        check(3, 0)
        if kind == "stale":
            words.append(0x81060000)  # must fault; testing actual guest access
        else:
            words += [0x38660000, 0x3960015d, 0x44000002]  # second free
            words += [0x6c688001, 0x69080002]  # clear CELL_EINVAL low word
            check(8, 0)
    words += [0x38600000, 0x48000008]  # success, branch over failure status
    failure_pc = len(words)
    words += [0x38600009, 0x39600003, 0x44000002]
    for pc in failures:
        words[pc] = 0x40820000 | ((failure_pc - pc) * 4)
    return tuple(words)


_HEAP_PROGRAMS = {"lv2-heap": "normal", "lv2-heap-stale": "stale", "lv2-heap-readonly": "readonly"}
_PROGRAMS.update({name: _heap_program(kind) for name, kind in _HEAP_PROGRAMS.items()})


def elf_image(descriptor: bool, program: str = "sum") -> bytes:
    addr = 0x1000
    off = 0x100
    has_bss = program == "lv2-clock" or program in _HEAP_PROGRAMS
    words = _PROGRAMS[program]
    code = struct.pack(f">{len(words)}I", *words)
    entry = addr
    if descriptor:
        descriptor_offset = (len(code) + 7) & ~7
        code = code.ljust(descriptor_offset, b"\0") + struct.pack(">QQQ", addr, 0x1800, 0)
        entry += descriptor_offset
    ident = b"\x7fELF\x02\x02\x01".ljust(16, b"\0")
    header = ident + struct.pack(
        ">HHIQQQIHHHHHH", 2, 21, 1, entry,
        64, 0, 1 if descriptor else 2, 64, 56, 2 if has_bss else 1, 0, 0, 0
    )
    load = struct.pack(">IIQQQQQQ", 1, 5, off, addr, addr, len(code), len(code) + 32, 0x100)
    if has_bss:
        load += struct.pack(">IIQQQQQQ", 1, 6, 0, 0x2000, 0x2000, 0, 16, 8)
    return (header + load).ljust(off, b"\0") + code


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--elf-v1", action="store_true")
    parser.add_argument("--program", choices=_PROGRAMS, default="sum")
    args = parser.parse_args()
    args.output.write_bytes(elf_image(args.elf_v1, args.program))


if __name__ == "__main__":
    main()

