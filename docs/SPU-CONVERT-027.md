# SPU fixed-point conversion: 0.27 delta

The four word-wise instructions CSFLT, CUFLT, CFLTS and CFLTU are implemented
from the [IBM/Sony/Toshiba SPU ISA v1.2 pp. 195–196, 220–223](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=220)
and the [IBM C/C++ language extensions v2.5 conversion intrinsics](https://informatica.uv.es/iiguia/AAC/ps3/documentacion/Language_Extensions_for_CBEA_2.5.pdf#page=38).
No emulator implementation code was copied; this is an architecture-based
functional model, not a physical Cell hardware comparison or timing claim.

## Numeric model and immediate encoding

These instructions use RI8, not the surrounding RI10 decoder. For integer
to float, `scale = 155 - I8`; for float to integer, `scale = 173 - I8`.
Every scale 0–127 is supported. All other raw encodings are architecturally
undefined and deliberately stop as unsupported **before retirement or
any mutation**, rather than assuming a particular hardware's behavior.

[`src/spu_single_convert.hpp`](../src/spu_single_convert.hpp) implements
scaled conversions using only bounded unsigned integer shifts and leading
bit counting. CSFLT and CUFLT interpret signed and unsigned 32-bit operands
respectively, divide exactly by 2^scale, then truncate toward zero to the
extended single format. Signed minimum magnitude is computed without host
signed overflow. The possible normal-result exponent ranges from 1 to 158.
A nonzero exact result below Smin becomes +0 and accrues UNF/DIFF in the
corresponding FPSCR word; overflow is impossible under the defined scale
range. Integer operand bits are not treated as floating special values.

CFLTS/CFLTU multiply by 2^scale, convert toward zero and saturate to the
signed/unsigned 32-bit integer ranges. A zero exponent is zero regardless
of fraction/sign; exponent 255 is extended finite rather than host IEEE
NaN/Inf. A negative unsigned result saturates to zero. Range checks occur
before shifts. The architecture specifies no FPSCR flags for these two
float→integer instructions, even for saturation or zero-like operands.
All double control bits and unrelated sticky flags are preserved. The
emulator conversion uses no host floating point.

## Original compiled guest

Project-owned [`tests/spu_convert.c`](../tests/spu_convert.c) implements
eight SIMD kernels. Two use GCC's generic vector conversion builtin,
the others use named SPU fixed-point conversion intrinsics. The pinned
public ps3dev SPU GCC 9.5.0 / GNU Binutils 2.22 toolchain used in
[0.23](SPU-MULTIPLY.md) builds the C under both `-O2` and `-Os` without
linking libraries. Both compile profiles emitted actual CSFLT, CUFLT,
CFLTS and CFLTU at scales 0, 16 and 127. The original standalone caller
[`tests/spu_convert_caller.S`](../tests/spu_convert_caller.S) invokes all
eight kernels, saves their results and reloads the signed scale-127 result.
No external compiler binaries, ELF or SDK library is shipped.

Actual incremental stop, unchanged ELF (both profiles):

| Decoder | Stop PC | Opcode | Retired | CLI result |
|---|---:|---:|---:|---|
| 0.25 | 0x170 | 0x76a6c183 (CSFLT scale 0) | 2 | Unsupported, rc 1 |
| 0.27 | 0x164 | 0x00002123 (STOP) | 42 | STOP 0x2123, rc 0 |

CLI `spu.r3=0,0,2407530496,201326592`. This scale-127 result corresponds
to +1 and -1 flushing to +0, signed minimum producing -2^-96
(`8f800000`), and 2^24+1 truncating to 2^-103 (`0c000000`). Other result
buffers independently cover saturation of a large positive signed result,
negative signed overflow, exponent-255 extended inputs and fractional
integer truncation.

Tested ELF hashes (symbol path metadata can differ):
- `-O2`: `f47658708c5932c35ac8d1a4eb287465878b035cc2035fc2d3cbfd772102d3bd`
- `-Os`: `48f3b83d2704a0681da5b0f9972ace9be310a537d8c434ab1f814cbb2e7681ae`

The independent mathematical oracle in
[`tests/spu_convert_oracle.hpp`](../tests/spu_convert_oracle.hpp) represents
scaled operands in binary64, which exactly represents 32-bit integers,
extended SPU single values and all 2^±127 scaling. It uses `frexp`/`ldexp`,
range comparisons and representable host integer casts, not the core's
bit normalization and saturation shifts. The direct suite checks **111,872
valid four-lane vectors**, including every legal scale, every 256×128
float exponent/scale pair for the two float→integer forms, every integer
bit-width and selected boundary values for both integer→float forms,
all rounding-control combinations, seeded and clean FPSCR flags,
register aliases, register 127, and PC wrap. It also checks **1,024 invalid
scale vectors** with every architecturally undefined I8 value in both
aliased and distinct destinations. These must stay atomic.

The separate compiled guest state oracle runs 4,577 input-pair vectors
per optimization profile (**9,154 ELF runs / 73,232 actual kernel calls**).
At the actual compiled instruction boundaries it verifies every full-vector
result and the accrued FPSCR immediately after each conversion, then
verifies saved buffers, unchanged inputs/guards, callee-saved registers,
stack pointer, and STOP. 288 representative runs compare the entire
remaining local store. The ordinary emulator CLI also runs both linked
ELFs directly.

## Reproduction

```sh
make test-spu-convert
make test-spu-convert-compiled SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/ps3dev/spu/bin/spu-as SPU_LD=/trusted/ps3dev/spu/bin/spu-ld
```

The default test requires only the ordinary host C++ compiler. The optional
compiled test requires local trusted SPU tools, produces the ELF in a
build directory and executes it as-is. It does not download tools, fixtures,
or external content. This verifies selected compiled SPU code, not a
commercial game, physical PS3, hardware performance, Windows runtime, or
in-game FPS.
