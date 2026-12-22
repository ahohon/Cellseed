# Two-slice SPU double add: exact restricted profile

The unchanged [GCC 9.5.0 SPU unsigned 64-bit conversion](https://raw.githubusercontent.com/gcc-mirror/gcc/7a15b5060a83ea8282323d92043c6152e6a3e22d/libgcc/config/spu/float_unsdidf.c)
now executes its real DFA and returns. There is no recognition of the ELF,
routine, caller, instruction address, input range or conversion pattern in
the interpreter. The same DFA instruction can be used by unrelated code.

## Architectural contract

[SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf):
pp. 197–201 (double arithmetic, exceptions, FPSCR), 203 (DFA), 235–236
(FSCRWR/FSCRRD). [IBM C/C++ Language Extensions for CBEA 2.3, chapter 9](https://informatica.uv.es/iiguia/AAC/ps3/documentacion/Language_Extensions_for_CBEA_v23.pdf#page=137)
describes the initial C double environment as nearest for both lanes. The
standalone emulator starts the FPSCR at zero: both RN fields encode nearest-even
and sticky bits are clear. This is an explicit initial environment, not a
claim about the state after a physical reset or every guest OS thread restore.

- Each doubleword of **both** operands must be positive finite normal or
  positive zero. RN0 and RN1 must each be 00. An unsupported operand or mode
  rejects the whole instruction: no register write, flags, PC advance or
  retirement, even if the other lane could have succeeded. These modes and
  operands are valid on hardware; their rejection is a limitation of Cellseed.
- The [software adder](../src/spu_positive_dfa.hpp) orders the magnitudes,
  aligns the smaller 53-bit significand with three extra bits including a
  sticky bit, adds, normalizes, and rounds to nearest with an even tie.
  Every intermediate fits in an unsigned 64-bit integer. No type-punning,
  host floating point, host rounding mode, or dependency on host IEEE behavior.
- INX is set in the corresponding slice iff the delivered result is not exact.
  Finite positive overflow yields positive infinity with OVF and INX.
  An infinity **input** remains unsupported. A result below the smallest
  normal is impossible in this restricted same-sign addition except exact zero.
- FSCRRD/FSCRWR expose the architected fields. Mask of readable/writable
  bits in big-endian word order: 00000f07, 00003f07, 00003f07, 00000f07.
  FSCRWR overwrites fields, dropping unused bits for deterministic readback;
  its false target is not modified. Arithmetic only ORs new sticky flags.
  INX is 00000800 in word 1 or 2; OVF is 00002000. Reserved instruction
  encodings stop. GNU as 2.40 independently encoded FSCRRD r3 as 73000003,
  FSCRWR r7 as 77400380 (false target r0), and DFA r3,r11,r13 as 59834583.

## Actual arithmetic crossing the old boundary

Base [SHLQBYI patch](SPU-U64-PREFIX.md) SHA-256
`54d09f4a08d857a688876003bd595b989e02657d675e2541e0b6d12d0fd25c6b`.
Rebuilt **the same bytes** with GNU SPU GCC 9.5.0, GNU as/ld 2.40.
Pinned C SHA-256 `3cba3e2ea5df3ca7ca969868bd5dc8e3ad1750e740ddf0332c54eb3e03a30f85`,
assembly `2d44cd766b2869ecac62687eb53bfa6ce4ce9475479cb810c5d953b2f0ef5de4`,
ELF `5d46854dc5f10ac3d3864ad6d632fae78fe3b621b2ea404525d350a8ffd0af8e`.
The original is GCC GPL-3.0-or-later with the GCC Runtime Library Exception
3.1; no source, assembly, object, ELF or toolchain from GCC is redistributed.

| Actual guest, default config | Reported stop | Retired |
|---|---|---:|
| SHLQBYI predecessor | Unsupported DFA 59834583 at 0x1c0 | 46 |
| This patch | Caller STOP 0x2123 at 0x10c | **50** |

For `ffffffff80000001`, the preferred doubleword is `43effffffff00000`;
the observed companion contains `41e0000000200000`. Only the preferred
doubleword is the scalar ABI return. Slice 0 sets INX, slice 1 stays exact.
UINT64_MAX rounds up to 2^64 (`43f0000000000000`). 2^53+1 and 2^53+3
are opposite tie-parity examples: they return 2^53 and 2^53+4 respectively.

## Verification

- **13,838 completed guest calls**, 12,417 inexact. The [independent direct
  uint64 oracle](../tests/spu_u64_prefix_state.cpp) uses integer division
  and remainder at the source integer's spacing, not the emulator's
  two-double addition. Every call checks independently prepared operands,
  result bits in both lanes, status, stored output and every byte of 256 KiB,
  adjacent guards, link and stack registers and the 48 preserved registers.
  Cases include all residue positions for two consecutive precision-losing
  buckets in exponent bands 53–63 and the last 2,048 unsigned integers.
  The same unmodified guest separately stops without side effects on DFA
  for all **15** RN0/RN1 combinations other than the modeled 00/00.
- **16,813 direct two-lane instruction vectors**. [Python's exact oracle](../tests/test_spu_dfa.py)
  adds two arbitrary-length integers in units of 2^-1074, then rounds their
  exact sum once. This differs structurally from the interpreter's fixed-width
  shifting/sticky path. All 2,046 exponent separations and all 2,046 normal
  exponent bands, ties of both parities, just above/below ties, significand
  carry, smallest normal, threshold of overflow, max+tiny, random fractions,
  aliases (including identical sources), and independent flags were exercised.
  Rejection covers both operand orders and either slot with negative zero,
  negative finite values, subnormals, infinities, signaling and quiet NaNs.
  [The test driver](../tests/spu_dfa_driver.cpp) individually writes/reads
  all 128 FPSCR bit positions and verifies false targets, reserved encodings,
  sticky persistence, clearing and all-register atomicity.
- [Project-owned 560-byte SPU ELF](../tools/make_spu_dfa_fixture.py):
  SHA-256 `df62653b312ff6bb9a429c4c7fa87ddc3c19bbdf60ce30fa311bde1dd529b284`.
  It writes FPSCR, adds a halfway tie and an exact sum in distinct slices,
  stores the result, reads FPSCR to r3 and stops after 8 instructions at
  0x11c. CLI value `spu.r3=0,2048,0,0`.
- Linux and ASan/UBSan exercise both the direct tests and the genuine GCC
  binary. No external files are needed for the default tests. The optional
  runner hashes the external source, generated assembly and ELF offline.

```sh
make test-spu-elf
make test-spu-u64-widen SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_U64_WIDEN_SOURCE=/trusted/source/libgcc/config/spu/float_unsdidf.c
```

No negative/cancellation/denormal/infinity/NaN **inputs**, directed rounding,
other FP arithmetic instructions or single-precision extended model are implied.
No PS3 hardware, native Windows, retail title, timing or FPS claim.
