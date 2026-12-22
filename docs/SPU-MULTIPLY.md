# SPU integer multiplication: Cellseed 0.23 delta

The public [IBM/Sony/Toshiba SPU ISA v1.2, pp. 72–77](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=72)
defines MPY, MPYU, MPYI, MPYUI, MPYA and MPYH. Implemented here from those
arithmetic rules, without copying emulator or compiler implementation code.
All operations take place independently in the four 32-bit slots. MPY and
MPYA use signed low halfwords, MPYU uses unsigned low halfwords; MPYH takes
the high halfword of RA and low halfword of RB, discarding the high product
bits and shifting the remainder left by 16. Immediate MPYI sign-extends the
ten-bit operand; MPYUI also sign-extends the immediate to **16 bits** before
interpreting it and the low halfword as unsigned. MPYA adds the 32-bit RC
word modulo 2^32, with no overflow flag. RT can alias any source. FPSCR
and unrelated registers/memory are unchanged. MPYHH, MPYS and MPYHHU remain
explicitly unsupported.

## Compiled guest

Project-owned [`tests/spu_mul.c`](../tests/spu_mul.c) contains six independent
kernels. Four are plain C scalar/vector multiplication; two exercise named
SPU intrinsics for unsigned immediate multiply and multiply-add. The
ordinary vector expression `a * b` lowers to three halfword multiplies
and two adds, independently confirmed in the generated assembly from GCC
SPU 9.5.0. This agrees with the [existing compiler target description](https://chromium.googlesource.com/chromiumos/third_party/gcc/%2B/b42cc22ad4b3cc4c4cd697052b8f1dd85df96d0a/gcc/config/spu/spu.md)
and the ISA's high-half multiplication programming note. No source from
these documents is included in the test.

Both `-O2` and `-Os` builds with `-ffreestanding -fno-builtin` emitted MPYH,
MPYU, MPY, MPYI, MPYUI and MPYA. The standalone original caller
[`tests/spu_mul_caller.S`](../tests/spu_mul_caller.S) invokes all six kernels,
saves their results and reloads the full 32-bit vector multiply. No runtime
or SDK library is linked. The compiler (GCC SPU 9.5.0), assembler and linker
(GNU Binutils 2.22) came from the pinned public
[ps3dev Linux x64 build](https://github.com/ps3dev/ps3dev/releases/tag/nightly-2026-12-18),
whose SHA-256 was checked against the earlier SPU milestone's recorded digest
`3bba4b949e1c01f6bda368faab309045af54799ee971e955f81dc5d0a3faa929`.
The archive is never bundled.

Same untouched ELF run in 0.22 and this delta (both optimization profiles):

| Decoder | Stop PC | Opcode | Retired | Host CLI result |
|---|---:|---:|---:|---|
| 0.22 | 0x170 | 0x78a10182 (MPYH) | 3 | Unsupported, rc 1 |
| 0.23 multiply delta | 0x160 | 0x00002123 (STOP) | 41 | Intended STOP 0x2123, rc 0 |

CLI `spu.r3=611057662,3016267404,2147483648,3221225472` on default fixture.
The tested ELF hashes below include linker symbol names; absolute paths may
change non-executed metadata. The test checks the actual decoder result,
not hashes alone.

- `-O2`: `e6d3b1732001eff9d08aa3c1a89dc1b459009b03b75fa3c0275b085ef4c7cdc8`
- `-Os`: `ec91207c1a83af01022daae95f88714834e614ffd42f44deff379851e0676841`

The separate host oracle verifies six result buffers from the unmodified ELF
on 4,321 adversarial/random input triples per optimization profile, or
**8,642 ELF runs / 51,852 actual kernel calls**. It uses direct widened
32-bit multiplication for the full-width vector result, rather than the
three partial products in the guest. Scalar C returns only promise the
preferred word; full-vector returns check every lane. The test checks the
input and output guards, callee-saved registers, stack pointer, FPSCR and
intended STOP; 272 representative runs additionally compare the entire
remaining local store. This is a genuine project-owned compiled guest, not
an external retail program or hardware timing benchmark.

The default test suite also evaluates **121,856** four-lane direct instruction
vectors with an independent signed 64-bit arithmetic oracle, all 1024 I10
encodings, all register-alias arrangements, sign boundaries, arbitrary data,
PC wrap and unchanged seeded FPSCR. Three adjacent unsupported opcodes are
checked to stay unsupported without retiring or altering state.

## Reproduction

```sh
make test-spu-multiply
make test-spu-multiply-compiled SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/ps3dev/spu/bin/spu-as SPU_LD=/trusted/ps3dev/spu/bin/spu-ld
```

The required default tests use only the ordinary host C++ compiler. The
compiler-built tests are optional and require local SPU tools; the script
never downloads external content. Guest ELFs and toolchains are not included
in the source patch. No assertion is made about arbitrary game binaries,
physical PS3 SPU timing, FPS or Windows execution of this patch.
