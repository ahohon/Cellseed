# Genuine compiler-built SPU memset for unaligned and block fills

This delta is relative to [the completed longjmp delta](SPU-LONGJMP.md)
(`ab6e908460780dd24843d5514f8f0f1bf5fd34f3a96d0cc262efd85b2dcee8d6`).
It adds six SPU instructions to the functional CPU. No change to memory,
ELF loader, GPU, PPU, LV2 or MFC. No external source, guest object/binary,
toolchain, SDK, game data or firmware is included. This is not a GPU, game,
real-console performance, or generalized compiler-compatibility result.

Historical observations below are for this original -Os delta. The following
[separate -O2 patch](SPU-MEMSET-O2.md) resolved the HBRP stop reported here
and tested both profiles on all 326 complete local-store images.

## Exactly what was run

1. [IBM/Sony/Toshiba Newlib SPU memset.c (three-clause BSD), immutable revision](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/memset.c);
   source SHA-256 `d93bf0f5957bc5fc21009694c671d7d1760917f6741be6d7ddd31ecc0d62ba00`.
2. Unmodified C source compiled by SPU GCC 9.5.0 from the public
   [ps3dev Linux x64 build](https://github.com/ps3dev/ps3dev/releases/tag/nightly-2026-12-18),
   archive SHA-256 `3bba4b949e1c01f6bda368faab309045af54799ee971e955f81dc5d0a3faa929`.
   Only the compiler, cc1 and GCC-provided include files were needed from this
   archive. No SDK runtime/library was linked. Size optimization, no builtin,
   no scheduling or prefetch/branch hints were selected as a fixed supported
   profile, **not** to claim all GCC outputs run. The second profile below is
   an explicit negative result, not a result omitted from the success rate.
3. Original caller, independent GNU SPU as/ld 2.40 (same build described in
   [SPU-NEWLIB.md](SPU-NEWLIB.md)). Normal SPU linker emulation,
   `-Ttext=0x100 -Tdata=0x3000 -e _start`. The GCC-generated routine is
   unchanged after compilation; neither stripping nor ELF rewriting is used.

```sh
spu-gcc -Os -ffreestanding -fno-builtin -mno-branch-hints -mno-safe-hints \
   -fno-schedule-insns -fno-schedule-insns2 -S memset.c -o memset.s
```

Compiler output SHA-256 `9924b2ee77965a2f1a247554db8a77821bf335475d9b4189658866a5e02cc6e4`;
complete independent guest ELF `ac3369ac39eb379f94822338349976d38045418d07dc800dd279eb511a91cd11`.

### Actual incremental stops, same ELF every time

The default destination is 0x5005, length 173, fill integer 0x1af: exercise
leading partial quad, 128-byte body, complete quads and trailing partial quad.

| Decoder state on top of preceding longjmp tree | Next actual instruction | PC | Word | Retired |
|---|---|---:|---:|---:|
| unchanged | ILH | 0x124 | 0x41818182 | 5 |
| + ILH | ANDI | 0x130 | 0x1403c18a | 8 |
| + ANDI | SFI | 0x138 | 0x0c000508 | 10 |
| + SFI | ROTQMBY | 0x13c | 0x3ba20b0b | 11 |
| + ROTQMBY | CGTI | 0x14c | 0x4cffcc0d | 15 |
| + CGTI | SHLQBY | 0x18c | 0x3be18b14 | 53 |
| + SHLQBY | caller's intended STOP 0x2123 | 0x110 | 0x00002123 | **59** |

The routine returned the original pointer 0x5005. All 173 selected bytes
became 0xaf. Neighbouring bytes were preserved. The CLI only prints registers;
the separate independent host oracle actually compares the bytes.

### Positive coverage and honest limit

* 320 offset/length cases (16 alignments × 20 selected lengths from 0 to 511),
  plus six cases near the beginning/end of the local store. Fill values include
  zero, a nonzero high part with low byte zero, and signed/unsigned bit patterns.
  Zero length preserves all bytes. A single byte at 0x3ffff and a longer fill
  ending at 0x40000 are both valid, with no wrap writes.
* Every case checks the returned pointer and full initialized target window
  including guards. Fifteen representative/boundary runs additionally compare
  the **entire rest of local store**, not just the two neighbouring quadwords.
  Total 326/326, 20–115 guest instructions each. Newlib may read neighbouring
  bytes in an accessible aligned local quad for its masked writes; this is a
  memory-output check, not an assertion that it never reads an adjacent byte.
  There is no source region or overlap precondition to exercise for memset.
* Separate instruction oracles: all 65,536 halfword immediates, all signed-I10
  patterns, signed compare edge values, every five-bit byte-shift count with
  distracting nonpreferred words, RT/RA/RB alias cases, zero-fill for counts
  16–31, and the still-unsupported adjacent immediate rotate-and-mask form.
* **A different actual compile** (`-O2 -ffreestanding -fno-builtin`, default
  target hint/scheduling settings) stopped on HBRP on this baseline, PC 0x12c, opcode
  0x35900000, 7 instructions retired. Tested on the same ABI inputs and caller.
  Unmodified independently linked `memset-O2.elf` SHA-256
  `14ded795097da79da86f528015e37701e283ddbec62540f4f1ee66327afce882`.
  No further unsupported opcode was seen in the selected -Os cases; the result
  does not imply support for arbitrary library binaries.

## Offline reproduction

```sh
make -j4 test
make test-spu-memset SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_MEMSET_SOURCE=/trusted/source/newlib/libc/machine/spu/memset.c
```

The optional runner hashes the external C source, compiler-produced assembly
and linked ELF before it executes the guest in Cellseed. All inputs are local;
nothing is downloaded by the runner. The normal suite has **no cross tools or
external code dependency**. It also runs an original standalone span-paint
fixture generated by `tools/make_spu_span_fixture.py`: 15 guest instructions
replace just bytes 5..8 in a 16-byte row with 0xa5, leaving the other bytes in
order. It is not labelled as the external memset routine. Original fixture
SHA-256 `7fc6c36c2624a75454700bfcd450486d54fa98091287d4154def43d0168e420b`,
register output `66051,77964709,2768833035,202182159`.

Architecture: [IBM SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
pp. 50, 65, 101, 124, 140 and 167 (ILH, SFI, ANDI, SHLQBY, ROTQMBY and CGTI).
