# Exact bounded SPU floating extend single to double (FESD, 0.52)

Primary specification: [IBM SPU ISA v1.2, January 27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf):
§9.2 p197 (IEEE double semantics and NaN propagation), §9.2.1
p198 (binary32/binary64 conversions, optional denormal behavior),
§9.3 pp200–201 (sticky flags), FESD p225. FESD converts the left
word of each source doubleword and ignores the right word completely.

Bounded exact FESD RR opcode 0x3b8:

* Signed IEEE binary32 normal operands widen exactly to binary64:
  preserve sign, exponent bias correction +896, 23 fraction bits
  placed into the high fraction bits of the 52-bit double field.
  No host floating-point dependence or discarded significant bits.
* Signed zeros and signed infinities are exact; the single positive
  canonical quiet NaN 0x7fc00000 maps to positive canonical
  0x7ff8000000000000, preserving sign/quiet/zero payload, no
  propagation loss. Other signs/payloads, signaling NaNs and
  denormal operands remain explicitly refused.
* Right words ignored, even arbitrary raw bit patterns. Both
  doubleword slices computed before committing destination. All
  RN fields preserved, and all modes yield same exact result;
  no rounding or flag addition for supported inputs. Reserved
  instruction fields and unmodeled operand classes atomically
  stop with unchanged GPR/FPSCR/PC/local store.

Independent Python oracle uses integer units 2^-149 and normalizes
the exact 24-bit significand to 53 bits, verifying no discarded bit.
**34,838** two-slice state vectors: 28,264 accepted, 6,574 atomic
refusals. All 254 normal binary32 exponent bands, sign/zero/infinity,
positive canonical QNaN, other NaN payload/sign/signaling and
denormal refusals, every mode RN pair, arbitrary ignored right
words, all 127 reserved fields, destination alias, full GPR/FPSCR/
PC/retirement and LS in step and run(1). Exact zero extension and
guest FSCRRD verify sticky flags regardless of mode.

## Actual unchanged public FPU ELF progress

The GPLv2 public RPCS3/ps3autotests fixture at pinned revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`, SHA256
`3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8`
(see [SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md)), remains external.
Strict historical metadata policy rejects; only explicit legacy-note
CLI loads unchanged original ELF from entry 0xf0. Four genuine
FESD operations reached from natural previous #225 stop:

| Prefix retired | PC | Both source left words | Doubleword results |
|---:|---|---|---|
|225|0x408|+0/+0|+0/+0|
|232|0x424|+0/+0|+0/+0|
|239|0x440|+0/+0|+0/+0|
|246|0x45c|+0/+0|+0/+0|

Each actual operation has independently checked all GPR/FPSCR,
PC/retirement, and complete 256 KiB LS; prior sticky FPSCR
`0000000000002c000000000000000000` unchanged. The entire initial
LS independently verified against original PT_LOAD ranges.
Deliberately incorrect expected bit rejects. Normal provider-free
CLI advances 225→254 real guest instructions, next natural
unsupported RCHCNT channel29 opcode 0x01e00e82 at PC 0x4170.
Atomic refusal verified; no implicit producer, no fake guest
lifecycle, expected output, exit, frame or FPS.

```sh
make all test-spu-fesd-052 build/inspect_public_spu_fesd_052
python3 tools/verify_public_spu_fesd_052.py build/cellseed /path/spu_fpu.spu.elf
make build/inspect_public_spu_frds_canonical_051
python3 tools/verify_public_spu_frds_canonical_051.py build/cellseed /path/spu_fpu.spu.elf --boundary
```

Previous canonical FRDS proof remains available at explicit historical
boundary. This patch is independent from host channel lifecycle patches;
no external ELF, SDK or game content included.
