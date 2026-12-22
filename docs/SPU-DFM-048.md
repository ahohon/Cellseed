# Bounded SPU double floating multiply, nearest-even (0.48)

Primary specification: [IBM SPU ISA v1.2, January 27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf):
DFM page 207; double-precision IEEE semantics and independent rounding modes
§9.2 page 197; sticky INX/OVF/UNF exceptions §9.2.2 pp.198–200; FPSCR
rounding control and exception fields §9.3 pp.200–201.

The RR instruction opcode 0x2ce multiplies the two independent binary64
lanes. Implemented subset:

* Positive/negative normal binary64 and signed-zero **inputs**; RN0=RN1=0
  (nearest-even). The sign of any result, including signed zero and
  overflow infinity, is the XOR of operand signs.
* A portable unsigned 53×53 exact significand product is retained in two
  uint64 limbs. Normalize at bit 104/105, use all discarded bits to
  resolve nearest-even, renormalize carry; no host FP, host rounding
  dependence, signed overflow or compiler-specific wide integer.
* Finite normal results set INX (0x0800) precisely when discarded product
  bits are nonzero. Overflow is detected after rounding in unbounded
  exponent range, as specified by §9.2.2. Overflow to signed infinity
  sets OVF|INX (0x2800). Each lane ORs into its own sticky FPSCR word; no
  unrelated status/controls or GPR changed.
* Non-nearest modes, NaN, infinity and subnormal input operands, and any
  nonzero product tiny before rounding are **explicit unsupported
  stops**, even if final rounding could produce zero or a normal.
  No denormal flush, approximate underflow, other rounding mode, or
  NaN policy is implied. Both lanes are computed before committing either
  destination or FPSCR. All rejected combinations leave PC, registers,
  FPSCR and local store unchanged.

The independent Python arbitrary-precision oracle expresses each input
in integer units 2^-1074 and the exact product in units 2^-2148, then
uses bit length and quotient/remainder rounding (independent of the
C++ two-limb implementation). **23,576** two-lane state vectors:
16,886 accepted, 6,690 refused. Checks include positive/negative
normal and signed-zero products, every exponent band, random fraction
pairs, all aliases, exact/rounding ties with even and odd lower
candidates, adjacent max-finite/overflow threshold products, sign
and flag isolation, each lane/operand's invalid inputs and tiny-result
refusal, all nonzero mode combinations. Both step and run(1) checked;
whole test LS, all GPR/FPSCR, status/retirement/PC exact, sticky flags
preserved after further exact zero multiplication and guest FSCRRD.
The overflow threshold cases are constructed from the exact halfway
significand product (2^54−1)×2^51, plus independent products immediately
below and above that threshold. Old unsupported markers now use DFMA,
which remains unsupported (rather than supported bounded DFM).

## Actual unchanged public SPU ELF progress

The GPLv2 public RPCS3/ps3autotests inputs at pinned revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc` are linked and hashed in
[SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md), not bundled.
Both remain rejected by strict standalone loader metadata policy; only
the explicitly selected historical-note profile accepts them.

FPU same unchanged ELF, SHA256
`3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8`:
normal entry 0xf0. Previously stopped on DFM 0x59c08182 at PC 0x1c8
after 67 instructions. Genuine RA and RB both contain
`7e37e43c8800759c0000000000000000`; FPSCR initially all zero. The first
lane squares a large positive normal and nearest-even overflows;
the second lane multiplies +0 by +0. Independent exact-integer oracle,
read-only full-state observer, and normal CLI agree on actual result:

* DFM RT: `7ff00000000000000000000000000000`
* FPSCR: `00000000000028000000000000000000` (OVF|INX in slice 0 only)
* All other GPRs, entire 256 KiB local store unchanged.
* The original guest advances by one real instruction to 68 retired and
  stops naturally on opcode 0x77200104 at 0x1cc, return code 1.

Observer independently checks all 256 KiB of loaded local store against
the pinned PT_LOAD mappings before execution. Wrong expected result
bit deliberately rejected. No guest completion, output, frame or FPS.

The original ALU ELF SHA256
`c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f`
remains at 163 instructions, opcode 0x01e00e82 (RCHCNT channel 29)
at 0x16d30. Real channel state is not modeled by this patch; no fake
mailbox response.

```sh
make all test-spu-dfm-048 build/inspect_public_spu_dfm_048
python3 tools/verify_public_spu_dfm_048.py build/cellseed /path/spu_alu.spu.elf /path/spu_fpu.spu.elf
make build/inspect_public_spu_halfword_link_047
python3 tools/verify_public_spu_halfword_link_047.py build/cellseed /path/spu_alu.spu.elf /path/spu_fpu.spu.elf --boundary
```

The previous AH/BISL observer now supports the explicit historical
boundary mode for later emulators. No external binaries, commercial
game content or SDK material in the source or test patch.
