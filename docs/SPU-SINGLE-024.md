# SPU single-precision comparison and multiplication, 0.24

This delta implements FCGT, FCMGT, FCEQ, FCMEQ and FM for all four word
lanes. The arithmetic model is the extended-range specification in
[IBM/Sony/Toshiba SPU ISA v1.2, pp. 195–206, 231–234](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=195)
and [Cell Broadband Engine Programming Handbook v1.1, p. 70](https://www.cresco.enea.it/LA1/cresco_sp14_ylichron/CBE-docs/CellBE_PXCell_Handbook_v1.11_12May08_pub.pdf#page=70).
No emulator implementation code was copied; this is an architecture-based
functional model, not a physical Cell hardware comparison or timing claim.

## Numeric model

In SPU single-precision extended range, **the maximal exponent is finite**
(not host IEEE float infinity/NaN). A zero exponent represents zero even
with nonzero fraction bits and either sign. FCEQ/FCGT compare the canonical
signed numbers; their magnitude counterparts ignore sign. A sign-magnitude
to unsigned-sort-key transform gives correct numeric ordering for the
entire encoding. The comparison result is a lane mask, all ones or zero.
No FPSCR changes occur, regardless of the separately controlled double
rounding modes. Compare+SELB may preserve the original zero-like operand's
raw bits; a selection is not a floating arithmetic result.

FM uses a full `uint64_t` product of two 24-bit significands and a separate
signed exponent. It truncates toward zero after normalizing the product.
A zero-like operand produces +0. A nonzero exact product below Smin
produces +0 and sets UNF/DIFF; an exact magnitude above Smax saturates to
signed Smax and sets OVF/DIFF. Overflow is detected **before** truncating,
including cases for which the truncated magnitude would equal Smax.
Input denorms and maximal exponents, and maximal exponent results, set
DIFF as specified. The corresponding lane's low three FPSCR bits accrue
these flags without changing other flags or any double rounding fields.
There are no host IEEE float operations in the emulator implementation.
The remaining single arithmetic (FA/FS/FMA etc.) and double multiply
are still unsupported. Implementation-specific hardware differences beyond
this architectural model have not been compared on a physical Cell.

## Original compiled guest

Project-owned [`tests/spu_compare.c`](../tests/spu_compare.c) implements a
compare-and-select operation using generic SPU intrinsics, four explicit
comparison-mask functions, and a plain C vector multiplication expression.
The same pinned public ps3dev SPU GCC 9.5.0 / GNU Binutils 2.22 toolchain
used in [the 0.23 multiply milestone](SPU-MULTIPLY.md) builds the source
under `-O2` and `-Os` without linking libraries. The emitted functions use
FCGT+SELB, FCEQ, FCMEQ, FCGT, FCMGT, and FM. Original assembly caller
[`tests/spu_compare_caller.S`](../tests/spu_compare_caller.S) invokes all six
kernels and stores all six unmodified full-vector outputs before STOP.
No guest ELF, external compiler or library is redistributed in the patch.

Actual incremental stops, same ELF at every point:

| Decoder | Stop PC | Opcode | Retired | CLI result |
|---|---:|---:|---:|---|
| 0.23 | 0x170 | 0x58410182 (FCGT) | 3 | Unsupported, rc 1 |
| + 4 comparisons | 0x1a0 | 0x58c10183 (FM) | 35 | Unsupported, rc 1 |
| + FM | 0x164 | 0x00002123 (STOP) | 40 | STOP 0x2123, rc 0 |

CLI selected results: `spu.r3=2139095041,8388607,4286578688,1065353216`.
The first lane is an exponent-255 input that compares above the maximal
IEEE-finite encoding; the second retains a raw positive denorm from a tie
between two zero-like operands, verifying correct FCGT+SELB behavior.
Tested ELF hashes (symbol path metadata can differ):

- `-O2`: `ed13b5e23540479d4340def9208ecebcbff8b436e215c09adf1933d19fed4dfc`
- `-Os`: `2b8db32d1b3c843e58e4f4f40c67ac02c2281bebe3ccf52c876cb7b2735a4b83`

The independent host oracle converts the architecture's encoded values
mathematically into binary64, not binary32. All extended SPU values and
the entire exact 48-bit product fit within binary64 precision and range.
It computes comparisons mathematically and calculates the multiply
result/flags using `frexp`/`ldexp`, rather than the implementation's encoded
order or normalization code. The optional compiled test executes 4,793
input vectors per profile: **9,586 actual ELF runs / 57,516 C kernel calls**.
Checks compare all six output quadwords, initial inputs and guard words,
callee-saved registers, stack pointer, STOP/retirement, the unchanged FPSCR
before FM, and accumulated flags afterward. 300 representative runs also
compare the entire remaining local store.

The default test verifies **428,175 direct four-lane vectors** (342,540
comparison instructions and 85,635 multiplies), covering every 65,536
exponent pair, all selected boundary pairs and alias combinations, exact
maximal and just-above-maximal products, underflow, signed zero-like
values, both status-preserving and clear starting flags, all double
rounding mode pairs, PC wrap, and pseudorandom bit patterns. Three still
unsupported arithmetic opcodes are checked not to retire.

## Reproduction

```sh
make test-spu-single
make test-spu-single-compiled SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/ps3dev/spu/bin/spu-as SPU_LD=/trusted/ps3dev/spu/bin/spu-ld
```

The default test uses the host C++ compiler, no cross tools. The compiled
optional test needs separately installed trusted SPU tools, writes the
original compiler output/ELFs into a build directory, and runs them as-is.
The script does not download tools, fixtures or external content. This
milestone proves selected compiled SPU code, not any PS3 commercial game,
Windows runtime, console performance, or in-game FPS.
