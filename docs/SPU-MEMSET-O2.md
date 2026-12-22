# The same Newlib SPU memset under normal GCC -O2 scheduling

Base: the [first memset change](SPU-MEMSET.md), patch SHA-256
`d21b84901bcf366b85b638a288b0c27a1f529eda4246db067d460a21d351d113`.
This delta extends the CPU decoder and tests only. It includes no upstream
code, compiler-generated assembly, guest objects or binary, toolchain,
firmware or game. Neither SPU clock cycles nor cache or branch-predictor
effects are modelled.

## Input and independently observed progress

Use the identical unmodified [Newlib SPU memset source](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/memset.c)
and GNU SPU GCC 9.5.0 / GNU as and ld 2.40 identified in [the previous report](SPU-MEMSET.md).
The caller and initial destination (0x5005), length (173), and fill (0x1af)
are unchanged. Unlike the separately preserved -Os experiment, GCC's normal
target branch-hint and scheduling options are used.

```sh
spu-gcc -O2 -ffreestanding -fno-builtin -S memset.c -o memset.s
spu-as -o memset.o memset.s
spu-as -o caller.o /path/to/Cellseed/tests/spu_memset_caller.S
spu-ld -Ttext=0x100 -Tdata=0x3000 -e _start -o memset-O2.elf caller.o memset.o
```

Source: `d93bf0f5957bc5fc21009694c671d7d1760917f6741be6d7ddd31ecc0d62ba00`.
Assembly: `0bff1f641e40c533864ba42a43ae9d76dcea83749983debffc9ed478e07fdc33`.
ELF: `14ded795097da79da86f528015e37701e283ddbec62540f4f1ee66327afce882`.
The original CLI ran this **same ELF** after each incremental decoder change;
these are executed stops, not static disassembly guesses.

| Last change present | Stopped on | PC | Word | Retired |
|---|---|---:|---:|---:|
| Base | HBR with P=1 (GNU HBRP) | 0x12c | 0x35900000 | 7 |
| HBRP | NOP r0 | 0x130 | 0x40200000 | 8 |
| NOP | HBRR | 0x27c | 0x120002af | 91 |
| HBRR | ROTMI | 0x280 | 0x0f3e4892 | 92 |
| ROTMI | SHLI | 0x288 | 0x0f61c994 | 94 |
| SHLI | CEQ | 0x31c | 0x78078a96 | 131 |
| CEQ | caller STOP signal 0x2123 | 0x110 | 0x00002123 | **170** |

## What is (and is not) implemented

The primary [IBM/Sony/Toshiba SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
pp. 19, 121, 139, 160, 191–194, 241, specifies the bit fields and behavior.
HBR with P=1 hints inline prefetch: RA is ignored; the split RO field must
be zero. We reject other RO values and the reserved four-bit field instead
of silently accepting them. HBR with P=0 retains its original behaviour.
HBRR is the relative branch-prediction hint: ROH, I16 and ROL are operands;
it does not transfer control or cause a data fetch. NOP does not write its
false destination. Nonzero reserved fields of NOP are rejected. None of these
model scheduling or prefetch speed; they only retire and advance PC. Other
hint opcodes (e.g. HBRA) are not implicitly accepted.

ROTMI right-shifts each unsigned word with a negated count modulo 64; SHLI
left-shifts each word with count modulo 64. Counts 32–63 yield zero rather
than an invalid host shift. CEQ writes one 32-bit mask per word, including for
overlapping sources and destination registers.

## Test results and reproduction

```sh
make -j4 test
make test-spu-memset SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_MEMSET_SOURCE=/trusted/source/newlib/libc/machine/spu/memset.c
```

The optional runner rebuilds and checks the immutable input, both assembly
digests and both ELF digests before each profile runs in Cellseed. Independent
host checks compare the complete 256 KiB local-store final state for each of
326 inputs per profile, seeded with a patterned background outside the
loaded segments. All target and guard bytes and the original return pointer
are checked. Tests cover every alignment, selected lengths 0–511 and six
local-store edge cases. They check final memory, not which bytes a CPU read.

- -O2: 326/326; 88–276 retired per call plus caller, 170 in CLI sample.
- Previous -Os: 326/326; 20–115, still 59 in CLI sample.
- Standalone instruction tests: 512 split RO values, all 128 ignored RA and
  false target choices, invalid P/RO and reserved forms, branch-hint fields
  on the local-store wrap boundary, all I7 shift patterns against a bitwise
  oracle (including aliases and boundary counts), and lane-wise CEQ masks.
- Original [hint/shift ELF generator](../tools/make_spu_hint_shift_fixture.py):
  nine guest instructions; result 0xffffffff,0,0,0xffffffff. It checks which
  of four words survive a five-bit left/logical-right round trip. File SHA-256
  `bac156a05f4955f3769c97b4b775404d7ade5cfc6d3d53b1bf463dda27a30aa3`.
- Host: Linux; regular suite and optional genuine guests, plus address/undefined
  sanitizers for SPU tests and both memset profiles. No native Windows or real
  Cell processor measurement, no game run or FPS inference.

No further unsupported instruction was reached for these two compiler profiles
and inputs. This says nothing about other compiler versions or routines.
