# SPU single-precision add/subtract and fused operations, 0.25

Adds FA, FS, FMA, FMS and FNMS, following the numerical model of
[IBM/Sony/Toshiba SPU ISA v1.2 pp. 195–206, 208–212](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=195)
and [Cell Broadband Engine Programming Handbook v1.1 p. 70](https://www.cresco.enea.it/LA1/cresco_sp14_ylichron/CBE-docs/CellBE_PXCell_Handbook_v1.11_12May08_pub.pdf#page=70).
The ISA specifies an exact unbounded intermediate multiplication for fused
operations, then final rounding and saturation. No third-party emulator
implementation is copied. This is a functional architecture model, not an
authoritative comparison against physical Cell hardware or timing.

## Arithmetic and flags

The existing SPU single extended-range mode interprets exponent 255 as
finite and exponent zero as zero independent of sign and fraction. FA/FS
perform addition/subtraction. FMA evaluates `A*B+C`, FMS `A*B-C`, and FNMS
`C-A*B`. Each operation processes four independent lanes and truncates only
its *final* number toward zero. It never uses host float or intermediate
FM rounding, saturation or underflow.

[`src/spu_single_sum.hpp`](../src/spu_single_sum.hpp) uses a fixed nine-limb
unsigned integer magnitude (576 bits) in units of 2^-298 and an explicit
sign. Every represented single normal is an integer multiple of 2^-149,
and every exact product is a multiple of 2^-298. The maximal product's
highest bit is 555; adding the largest single value still fits, so no
unbounded allocation is required. Terms of differing exponents align
exactly, even for subtracting the smallest nonzero value from one or
adding it to Smax. The magnitude is compared against Smin/Smax before
truncation; saturation, +0, and per-lane OVF/UNF/DIFF flags follow the
architecture. Only the final arithmetic result is subject to those limits;
input denorms or exponent 255 and final exponent 255 set DIFF. The low
three FPSCR bits accrue per lane, preserving all other status and control
bits. Sources are read before destination commit, including RT=RC.

## Independent compiled guest

Project-owned [`tests/spu_fused.c`](../tests/spu_fused.c) includes ordinary
C vector addition/subtraction and three explicit fused SPU intrinsic
kernels. The same pinned public ps3dev SPU GCC 9.5.0 / GNU Binutils 2.22
toolchain from [0.23](SPU-MULTIPLY.md) builds the original C at both `-O2`
and `-Os`, without any runtime linkage. Its generated instructions are
FA, FS, FMA, FMS, FNMS. The unchanged standalone caller
[`tests/spu_fused_caller.S`](../tests/spu_fused_caller.S) invokes all five
functions, stores all five outputs, then reloads the FMA quad for the
ordinary CLI. No external compiler binaries, ELF or SDK library is shipped.

Actual incremental stops, same ELF at all stages (both profiles):

| Decoder | Stop PC | Opcode | Retired | CLI result |
|---|---:|---:|---:|---|
| 0.24 | 0x170 | 0x58810183 (FA) | 3 | Unsupported, rc 1 |
| + FA/FS | 0x180 | 0xe0610185 (FMA) | 16 | Unsupported, rc 1 |
| + FMA/FMS/FNMS | 0x160 | 0x00002123 (STOP) | 35 | STOP 0x2123, rc 0 |

CLI `spu.r3=3212836863,2147483647,679477248,12582912`. These FMA
results are respectively `bf7fffff`, `7fffffff`, `28800000`, `00c00000`:
* `1*Smin - 1` is the negative value immediately below magnitude one.
* `Smax*2 - Smax` is exactly Smax; saturating the intermediate would fail.
* `(1+2^-23)^2 - (1+2^-22)` is exactly 2^-46; rounding the product first
  would cancel the result to zero.
* `Smin*0.5 + Smin` is 1.5*Smin; flushing an intermediate underflow would fail.

The tested ELF hashes (symbol path metadata can differ):
- `-O2`: `549405bceafef004cdae3c8a761c7309fb9d0080a65cbfeab68c7f6fb3f7472a`
- `-Os`: `609ed83a9bba34914d93ee14869741db142e67368dcdd225bf3fe2aae8b1007e`

The oracle in [`tests/spu_fused_oracle.hpp`](../tests/spu_fused_oracle.hpp)
uses signed per-bit polynomial coefficients, expands each product into
individual mantissa bit pairs, and performs Euclidean carry propagation
followed by two's-complement magnitude extraction. This is independent of
the implementation's packed limb products/add/sub and does not rely on
host floating-point precision or rounding. The default tests cover
**180,217 four-lane vectors** (154,870 add/subtract and 25,347 fused), all
65,536 add/sub exponent pairs, all product exponent bands against sixteen
representative exponent samples and random third operands, every fused
register alias arrangement, exact cancellation and rounding boundaries,
all double rounding modes, seeded and clean flags, PC wrap, and register 127.
The formerly unsupported word `0xffffffff` is now decoded as valid FMS
with all four registers equal to 127; generic unsupported sentinels in
CPU/ELF tests now use the still-unsupported DFM instead.

The separate compiled guest state oracle runs 4,642 input triples per
optimization profile (**9,284 ELF runs / 46,420 actual kernel calls**).
At the actual compiled instruction boundaries it verifies every full-vector
result and the accrued FPSCR immediately after each arithmetic instruction,
then verifies the saved buffers, unchanged inputs/guards, callee-saved
registers, stack pointer, and STOP. 292 representative runs compare the
entire remaining local store. The prior 0.24 test's unimplemented-instruction
checks now use DFM/DFMA/DFMS, still explicitly unsupported.

## Reproduction

```sh
make test-spu-fused
make test-spu-fused-compiled SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/ps3dev/spu/bin/spu-as SPU_LD=/trusted/ps3dev/spu/bin/spu-ld
```

The default test requires only the ordinary host C++ compiler. The optional
compiled test requires local trusted SPU tools, produces the ELF in a
build directory and executes it as-is. It does not download tools, fixtures,
or external content. This verifies selected compiled SPU code, not a
commercial game, physical PS3, hardware performance, Windows runtime, or
in-game FPS.
