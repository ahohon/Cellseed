# SPU insertion control instructions

IBM Synergistic Processor Unit Instruction Set Architecture v1.2,
pp.40–47 and Appendix B pp.265–266:
https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf

Eight instructions CBD/CBX, CHD/CHX, CWD/CWX, CDD/CDX generate
SHUFB insertion control. Width=1,2,4,8 bytes; immediate I7 is signed
(d-form) or preferred word RB (x-form), added to preferred RA word.
Take low 4 address bits, align down to width. Initial control is
byte sequence 0x10..0x1f (RB of later SHUFB); replace width contiguous
selectors at that location with 3, 2..3, 0..3, or 0..7 (preferred
source bytes of later SHUFB). No local-store read/write, no alignment
or address fault; state outside destination register unchanged.
All source fields captured before destination writes.

Independent tests: 27,713 cases including every I7 × address nibble,
x-form low-nibble pairs, signed values/address wrap, source/dest
aliases including all registers identical, seeded FPSCR, full GPR
and complete test local-store comparisons, both step/run. Still
unsupported neighbour ROTQBY rejected (no changes).

## Actual unchanged public SPU ELF diagnostic

Open RPCS3/ps3autotests CPU ALU fixture, pinned revision
b5cff063354cbfaa8027621f39561e4a2a1543dc:
https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/spu_alu
ELF SHA256 c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f
(122932 bytes). Production standalone loader still rejects section
18, a nonloaded SPUNAME note with opaque fixed 32-byte descriptor
(no terminator) rather than the existing narrowly supported GNU
note profile. This patch does not change that rejection.

A separate read-only observer accepts only the pinned header and
program segments to diagnose the native CPU execution. Python wrapper
verifies the entire ELF hash, source bytes unchanged, normal CLI
rejection unchanged. The observer loads exactly the two PT_LOAD
ranges, zeroes BSS, starts at original ELF entry 0xd0 with the same
zeroed registers as standalone, does not interpret note/path, patch
guest code, inject startup values, or model any syscall/channel.

Baseline: 51 retired, CWD opcode 0x3ec00084 at PC 0x174, RA1
preferred value 0x3cdb0. Candidate retires this genuine instruction;
result 000102031415161718191a1b1c1d1e1f exact, all other GPR/FPSCR
and entire 256 KiB local-store unchanged. Candidate resumes to next
natural unsupported ROTQBY (0x3b810102) at PC 0x1b0, 72 retired.
Negative control flips one expected mask bit: real-state comparison
rejects with code 1. No guest output, lifecycle, completion or FPS.

Optional test:
make build/inspect_public_spu_controls_045
python3 tools/verify_public_spu_controls_045.py build/cellseed /path/spu_alu.spu.elf --baseline-observer /path/baseline-observer

The observer is not a loader, not a way to run arbitrary executables;
normal --spu-elf remains fail-closed. No external ELF or source
bundled. Next work: independently verify and support the specific
SPUNAME metadata profile and ROTQBY to reach further natural
instructions through the production standalone entry point.
