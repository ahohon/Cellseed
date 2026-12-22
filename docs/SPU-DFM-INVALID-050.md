# Exact DFM infinity-times-zero invalid operation (0.50)

Independent incremental patch after bounded DFM (0.48) and FRDS (0.49).
Primary specification: [IBM SPU ISA v1.2, January 27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
§9.2 p197 (default QNaN for operations producing a NaN without NaN
inputs; sign zero, high fraction bit one, other fractions zero),
§9.2.2 pp198–200 (multiplication of infinity by zero is invalid),
§9.3 pp200–201 (sticky double-precision flags, INV in each slice),
DFM p207.

In addition to the earlier nearest-even signed normal/zero DFM
input profile, accept only the new precisely specified class:
one operand is exact positive/negative infinity, the other
positive/negative zero, in either order. Return default positive
quiet NaN `0x7ff8000000000000`, OR INV=0x0400 into the corresponding
double-precision FPSCR word. There is no NaN input, no possibly
noncompliant NaN propagation and no inexact/overflow flag added.
Existing sticky flags preserved. No general infinity, NaN
propagation, denormal inputs, tiny result, or nonnearest mode
support is introduced; all unsupported conditions refuse entire
instruction atomically, even when the other lane could produce
a valid/default-NaN result.

**20,072** new two-slice state vectors, independent exact class plus
the prior Python big-int finite product oracle: 8,192 accepted,
11,880 atomic refusals. Includes all infinity/zero sign pairs and
operand orders, both/individual lanes, combinations with finite
normal exact, inexact or overflow outputs, signed zero, existing
sticky flags, aliases, every nonzero mode, unsupported infinity
products, NaN, denormal and tiny result in either lane. Both step
and run(1); full GPR, PC, retirement, FPSCR and LS unchanged outside
the specified commit; guest FSCRRD and subsequent exact zero
multiplication preserve sticky flags.

## Actual unchanged public FPU ELF progress

The GPLv2 public RPCS3/ps3autotests fixture at pinned revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`, SHA256
`3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8`
(see [SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md)), remains
separate and not bundled. Strict standalone metadata policy still
rejects; only explicit historic-note profile allows execution.

At the natural previous #85 stop PC 0x210, genuine DFM
0x59c08182 receives RA `7ff00000000000000000000000000000`,
RB all zero and sticky FPSCR
`00000000000028000000000000000000`. Exact default QNaN and +0:
`7ff80000000000000000000000000000`. Only INV is newly ORed into
slice0, giving FPSCR `0000000000002c000000000000000000`.
Whole GPR/FPSCR/PC/retirement and 256 KiB local-store verified
against independent observer; initial LS matches pinned PT_LOAD;
incorrect oracle bit fails for genuine instruction. Ordinary
CLI naturally reaches #86, PC 0x214 opcode 0x77200104 FRDS
with QNaN input. This class remains unsupported by bounded FRDS
and a repeated step verifies atomic refusal, no state changes.
Return code 1, no successful guest completion/output/frame/FPS.

```sh
make all test-spu-dfm-invalid-050 build/inspect_public_spu_dfm_invalid_050
python3 tools/verify_public_spu_dfm_invalid_050.py build/cellseed /path/spu_fpu.spu.elf
make build/inspect_public_spu_frds_049
python3 tools/verify_public_spu_frds_049.py build/cellseed /path/spu_fpu.spu.elf --boundary
```

Previous bounded FRDS proof remains available at explicit historical
boundary, not assuming invalid DFM must stay unsupported.
No external ELF, SDK or game content is bundled.
