# Independent Newlib SPU string comparison

Base: the [finished strlen tree](SPU-STRLEN.md), patch SHA-256
`8f91c996b0ccb146e51bb67cc6db4cf4a62e9ae8ff127e6de72d36e0f9d17b61`.
A genuine compiled string comparison revealed four missing SPU operations:
NOR, CLGTB, ROTM, ANDC. No change to memory, loader, MFC, PPU or graphics.
This patch includes no upstream source, external guest objects/binaries,
SDK, cross-compiler, game or firmware.

## Exactly what ran

The original IBM/Sony/Toshiba three-clause BSD
[strcmp.c](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/strcmp.c)
and [vec_literal.h](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/vec_literal.h)
are pinned to `80c6ead24280c15ec859c63ce73924bb948b8323`. This is the
vectorized SPU implementation, not generic scalar libc. It was compiled
unchanged using GNU SPU GCC 9.5.0 and GNU SPU as/ld 2.40 with no linked SDK
libraries. The toolchain provenance is in [the memset report](SPU-MEMSET.md).

- Source SHA-256: `f35b65090a01b30adc3d3a057a604f50449b0994741522e58d924136117bbbad`.
- Header SHA-256: `29f17e21f2d5176d2df4567b0626a15cb207d6bef23124a16045a2db8d3d47e1`.

```sh
spu-gcc -O2 -ffreestanding -fno-builtin -I. -S strcmp.c -o strcmp.s
spu-as -o strcmp.o strcmp.s
spu-as -o caller.o /path/to/Cellseed/tests/spu_strcmp_caller.S
spu-ld -Ttext=0x100 -Tdata=0x3000 -e _start -o strcmp.elf caller.o strcmp.o
```

| Mode | Assembly SHA-256 | GNU ELF SHA-256 |
|---|---|---|
| -O2 | `f3c5f90bf98287ac719978c95a9d0846d4e8de1e976900f89009045b511c529c` | `a9b634388af63610aa62e7101087e08f961a916146f31fc8ca3191ab8149f2b9` |
| -Os with branch hints/scheduling disabled as for memcpy | `932836b6c007309aa1f09e173c01a912ede2ec8fc540a4f850ab101698611145` | `ac8216ff7b3ae026ec381d5e63fb6e760d90e0574d23c5ca259d726938ba1d03` |

### First actually reached stops (same -O2 ELF each time)

The original [project-owned caller](../tests/spu_strcmp_caller.S) supplies
two strings, at 0x3043 and 0x30a9, with identical first 51 bytes. The first
mismatch is 0x80 versus 0x7f; the following mismatch is 0x01 versus 0xff.
Only the unsigned order of the first mismatch may determine the result.

| Last change present | Stopped on | PC | Instruction | Retired |
|---|---|---:|---:|---:|
| Unchanged strlen tree | NOR | 0x170 | 0x09250a17 | 27 |
| NOR | CLGTB | 0x188 | 0x5a048883 | 87 |
| CLGTB | ROTM | 0x1b0 | 0x0b280ca2 | 97 |
| ROTM | ANDC | 0x1c8 | 0x58299383 | 103 |
| ANDC | Caller STOP 0x2123 | 0x10c | 0x00002123 | **106** |

The separate -Os ELF originally stopped at NOR, PC 0x158, opcode
0x0924c994, after 21. It now returns in 99 instructions. Both default
calls return +1. The host checks only the sign in preferred r3 for the
general corpus; C does not mandate a particular nonzero magnitude.

## Independent tests

Each compiler profile passed **10,584/10,584** comparisons (4,191 negative,
2,201 equal, 4,192 positive); **21,168 total**. The host scalar reference
stops on the first differing unsigned byte or shared NUL. The setup also
requires the intended relation to agree with that byte-by-byte oracle.

* All 256 pairs of starting alignments × 8 prefix lengths (0..63 selected)
  × 5 outcomes: unsigned order in each direction, identical bytes through a
  terminator despite differing tail bytes, and either string ending first.
  Extra cases cover common prefixes through 4095 bytes, equal and overlapping
  read-only addresses, the last local-store byte as terminator and low addresses.
* Every return includes a comparison of the entire 256 KiB local-store image,
  the result sign, r1, r80–r127, stop PC and signal. These check final memory
  and selected ABI state, not the exact read footprint: compiled vector code
  can fetch complete quads around the logical string. All inputs are valid
  terminated strings; no claims about null or unterminated inputs.
* -O2: 52–4642 instructions per test including caller. -Os: 48–4383.
  No further missing instruction surfaced on these two binaries and inputs.
* [Primary SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf)
  pp. 98, 113, 138, 168: NOR complements the OR of the pair; ANDC complements
  **RB** only. CLGTB compares 16 corresponding unsigned bytes and emits
  0xff/0 per byte. ROTM uses each word's own negated RB modulo 64 and
  logically shifts right, yielding zero for counts >=32.
* ISA tests cover all 65,536 ordered byte pairs in every lane, signedness
  discrimination, mixed ROTM word counts, NOR/ANDC truth tables, aliases
  (including both sources equal), and an adjacent unsupported opcode that
  must not retire or alter registers.
* New [project-owned mask/filter fixture](../tools/make_spu_unsigned_filter_fixture.py):
  applies unsigned thresholds to 16 channel bytes, removes flagged comparison
  positions, and returns a packed mask (0x442). Eleven instructions with
  PC 0x128; SHA-256 `96fb8a22f5090e61060eb092ac77c95918fe7b3fe782e7792b04d48de68647b4`.

## Commands

```sh
make -j4 test
make test-spu-strcmp SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_STRCMP_SOURCE=/trusted/source/strcmp.c SPU_VEC_HEADER=/trusted/source/vec_literal.h
```

The optional runner uses local tools and pinned source, assembly and ELF
digests. Wrong source/header and mutually conflicting routine switches were
observed to fail before a guest ran. The normal suite has no upstream source
or cross-compiler dependency. Full native Linux regressions and targeted SPU
ASan/UBSan tests passed. No Windows-native, physical console, title boot or
FPS measurements are implied.
