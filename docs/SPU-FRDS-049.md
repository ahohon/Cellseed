# Bounded SPU round double to single (FRDS, 0.49)

Primary specification: [IBM SPU ISA v1.2, January 27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
§9.2.1 p198 (IEEE conversions), §9.2.2 pp198–200 (INX, overflow,
tiny-before-rounding), §9.3 pp200–201 (rounding fields and sticky
double-precision FPSCR status), FRDS p224 (opcode 0x3b9, left word
per doubleword slice, right word zero).

The bounded nearest-even-only profile converts binary64 to binary32:

* Signed-zero and both signed infinity values convert **exactly** with
  zero new flags. Signed finite normal input and normal/overflow
  output supported. All finite products/rounding use integer bits,
  not host floating point.
* Extract 53-bit significand, retain 24 bits, use all discarded bits
  for ties-to-even and renormalize; target exponent bias adjustment.
  Inexact finite result ORs INX=0x0800 into the corresponding
  double-precision FPSCR slice. Overflow after unbounded-exponent
  rounding yields signed infinity and sticky OVF|INX=0x2800.
* Left words filled with the target binary32 encodings and right
  words zero. Source read before committing destination; both slices
  computed before any destination/FPSCR change, so alias and
  transactional refusal are safe.
* NaN/downstream denormal input, every finite nonzero input tiny
  before rounding in binary32, nonnearest RN fields and nonzero
  reserved instruction fields remain unsupported with unchanged
  PC, GPR, FPSCR and LS. No approximation or flushing is implied.

Independent Python oracle uses integer units of 2^-1074 and quotient/
remainder to round to binary32, separately from fixed-bit C++ code.
**23,582** two-slice full-state vectors (9,475 accepted, 14,107
rejected): every double input exponent band, random fractions/signs,
signed zeros and infinities, exact max finite and just below/above
halfway overflow threshold, even/odd ties, all 127 reserved fields,
each invalid operand lane and all nonzero mode combinations.
Tests both step and run(1); check all GPR/FPSCR/PC/retirement and
whole test LS, sticky flags via guest FSCRRD and exact zero
conversion after each nearest-mode case.

## Actual unchanged public FPU ELF progress

The GPLv2 public RPCS3/ps3autotests fixture at pinned revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`, SHA256
`3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8`
(see [SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md)) is not bundled.
Strict standalone ELF policy stays unchanged; only the explicit
historical-note profile executes it. Through ordinary CLI from
original entry 0xf0 the guest advances 68 -> 85 real instructions.

At the old #68 stop PC 0x1cc, genuine FRDS 0x77200104 accepts the
prior DFM overflow's +infinity/+0 input
`7ff00000000000000000000000000000`, yielding
`7f800000000000000000000000000000`. At #76 PC 0x1ec, the second
genuine FRDS on -infinity/+0 yields
`ff800000000000000000000000000000`. Existing sticky FPSCR
`00000000000028000000000000000000` is unchanged both times
(no new exception). Entire loaded local store independently verified
against the original PT_LOAD mappings, both real instructions'
full GPR/FPSCR/PC/retirement and entire LS exact, incorrect oracle
bit rejected. At next natural blocker #85 PC 0x210 opcode
0x59c08182, genuine DFM inputs are +infinity and +0, an invalid
operation still explicitly outside DFM's bounded input profile;
retry proves whole-state unchanged and no false continuation.

No guest success, expected output, frame or FPS. This patch is
independent of the 0.49 mailbox patch; ordinary CLI and channel
producer policy are not changed here.

```sh
make all test-spu-frds-049 build/inspect_public_spu_frds_049
python3 tools/verify_public_spu_frds_049.py build/cellseed /path/spu_fpu.spu.elf
make build/inspect_public_spu_dfm_048
python3 tools/verify_public_spu_dfm_048.py build/cellseed /path/spu_alu.spu.elf /path/spu_fpu.spu.elf --boundary
```

The previous DFM observer preserves the old proof with explicit
historical boundary rather than requiring FRDS to stay unsupported.
No external ELF, SDK or game content is bundled.
