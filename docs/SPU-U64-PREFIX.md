# Historical SHLQBYI milestone: exact prefix, not yet a conversion result

The later [bounded DFA/FPSCR milestone](SPU-DFA.md) completes this exact guest under nearest-even.
The stops below describe the preceding SHLQBYI-only snapshot.

Based on the [u32 widen patch](SPU-U32-WIDEN.md),
SHA-256 `4433529070048b709e1bb30546d8154a41d723c7e6015b4aea467372f094902a`.
The only new guest capability here is the **integer** SHLQBYI instruction.
No host floating-point operations or changes to the register file layout, ABI, ELF loader or local store layout.

## Verified operation

[IBM/Sony/Toshiba SPU ISA v1.2, p. 125](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=125)
defines an immediate count of bytes from the low five bits of the seven-bit instruction field.
0 copies the 16-byte source; 1–15 remove that many bytes from the most significant
end and fill the low end with zeros; 16–31 yield all zero. Larger raw I7 values
repeat those cases. The source register is consumed before committing the destination
(also valid in-place). GNU SPU as emitted `3fe2058d` for RT 13, RA 11, count 8.
A register count (SHLQBY), a bit count (SHLQBII) and a rotate (ROTQBYI) are different.

The [independent unit test](../tests/spu_shlqbyi_ops.cpp) checks
**65,536** cases: 128 immediate encodings × 128 starting bit positions ×
one-hot and one-cold × distinct and aliased destinations. It numbers bits
from the opposite end to the byte-oriented implementation and compares every
register and the retired PC. A separate [project-owned standalone ELF generator](../tools/make_spu_strip_tag_fixture.py)
removes a 5-byte tag from a 16-byte record, writes the result at 0x210,
clears the return register, then reloads it. ELF SHA-256
`09df1a5c298209c0f0316d812d1501c89c53eb11610feec79232ee19bdd266bd`, 544 bytes.
Six retired instructions, STOP 0x2123 at 0x114; r3 as hex words:
`00ff1380 2468ace0 5ac39900 00000000`.

## Where the independent arithmetic actually stops

Pinned [GCC 9.5.0 SPU float_unsdidf.c](https://raw.githubusercontent.com/gcc-mirror/gcc/7a15b5060a83ea8282323d92043c6152e6a3e22d/libgcc/config/spu/float_unsdidf.c)
(commit `7a15b5060a83ea8282323d92043c6152e6a3e22d`; GPL-3.0-or-later with
the GCC Runtime Library Exception 3.1). Nothing from the source, compiler,
disassembly, object or ELF is shipped in this patch.
GNU SPU GCC 9.5.0 `-O2 -ffreestanding -fno-builtin`, GNU as/ld 2.40; exact
[previously documented toolchain](SPU-MEMSET.md) and [original caller](../tests/spu_u64_prefix_caller.S).

| Artifact | SHA-256 |
|---|---|
| Unchanged external C source | `3cba3e2ea5df3ca7ca969868bd5dc8e3ad1750e740ddf0332c54eb3e03a30f85` |
| Compiler-generated assembly | `2d44cd766b2869ecac62687eb53bfa6ce4ce9475479cb810c5d953b2f0ef5de4` |
| Exact guest ELF (unchanged between both runs) | `5d46854dc5f10ac3d3864ad6d632fae78fe3b621b2ea404525d350a8ffd0af8e` |

| Last change present | Executed stop | PC | Instruction | Retired |
|---|---|---:|---:|---:|
| u32 widen | unsupported SHLQBYI | 0x1bc | 0x3fe2058d | 45 |
| SHLQBYI | unsupported DFA | 0x1c0 | 0x59834583 | 46 |

The arithmetic helper prepares two binary64 addends: high 32 input bits scaled by
2^32, and low 32 input bits. Both are exactly representable. For scalar input
`ffffffff80000001`, r11 holds the bits `43efffffffe00000 41e0000000200000`;
the new shift prepares r13 as `41e0000000200000 0000000000000000`.
These are **operands**, not the sum or a C return value. The next instruction
is now reached, but returns an unsupported-instruction stop without retiring.

**3,602 input cases:** zero; every one-bit position of the 64-bit argument and neighbours;
all exponent-band combinations of its two words; deterministic pseudorandom values;
changed nonpreferred data. [The test](../tests/spu_u64_prefix_state.cpp) uses an independent
integer-only mathematical encoding of the two operands. It checks every register on
the actual shift, the link and stack registers and the 48 callee-preserved registers,
and the entire 256 KiB local store including the untouched output and guards. Retrying
the unsupported DFA twice must not retire it, change a register, change memory or advance PC.

**Boundary:** this model has no FPSCR. DFA needs two doubleword operations, rounding
modes independently selected per slice, and accrued exception flags; ISA pp. 197–201 and 203.
Even finite normal inputs can require rounding when the sum exceeds 53 significant bits.
The instruction is intentionally not approximated with host `double`. The real guest
does not return; no uint64-to-double success, game compatibility, FPS, hardware timing,
physical Cell comparison, or Windows runtime verification is claimed.

## Offline reproduction

```sh
make test-spu-elf
make test-spu-u64-prefix SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_U64_WIDEN_SOURCE=/trusted/source/libgcc/config/spu/float_unsdidf.c
```

The optional runner rejects a source/assembly/ELF digest mismatch. It expects
the real CLI to exit 1 at DFA, not simulate success. The normal suite needs
no external guest source or toolchain; Linux and ASan/UBSan are the reference
test environments for this source patch.
