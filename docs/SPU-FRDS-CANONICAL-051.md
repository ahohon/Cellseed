# Exact SPU FRDS positive canonical quiet NaN (0.51)

Incremental patch after bounded FRDS (0.49) and DFM invalid
infinity-times-zero (0.50). Primary: [IBM SPU ISA v1.2, January
27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
§9.2 p197 (quiet NaN encoding and propagation rule), §9.2.1 p198
(IEEE binary64/binary32 conversions), §9.2.2 pp198–200 (exception
conditions), §9.3 pp200–201 (sticky flags), FRDS p224.

One new bounded input class only: positive canonical quiet binary64
NaN `0x7ff8000000000000`. It narrows to positive canonical quiet
binary32 `0x7fc00000`, stored in each slice's left word with right
word zero. The quiet bit remains set, positive sign and zero payload
are preserved exactly. This is proper propagation of that one canonical
input, not a substituted different NaN. No newly raised INV, NAN
(noncompliant propagation), INX, or other exception; existing sticky
status unchanged. Other NaN signs/payloads, signaling NaNs, nonnearest
rounding controls, reserved fields and all prior unsupported operand/
tiny-result classes remain explicit atomic stops. Both slices computed
before commit, aliases safe. Prior normal, zero, signed infinity and
finite overflow behavior preserved.

Independent raw-bit oracle classifies only this exact canonical input
and delegates previous finite conversion to arbitrary integer oracle.
**10,198** extra two-slice state vectors: 4,706 accepted, 5,492
atomic refusals. Includes canonical in each/both slices, every other
payload bit and sign, signaling NaN rejection, all nonzero mode and
reserved controls, mixtures with exact/rounded/overflow normal,
infinity, zero and unsupported lane, alias, sticky INV/NAN/INX
preservation. Full GPR/FPSCR/PC/retirement and LS checked for step
and run(1); subsequent exact zero and FSCRRD verify sticky flags.
Prior FRDS 23,582-vector corpus retained (the prior unsupported
canonical input probe now uses an explicitly noncanonical quiet
payload, maintaining its old rejection test and counts).

## Actual unchanged public FPU ELF progress

The GPLv2 public RPCS3/ps3autotests fixture at pinned revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`, SHA256
`3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8`
(see [SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md)), remains external,
not bundled. Strict standalone historical-note rejection unchanged.
The explicit historical-note CLI starts from original entry 0xf0
with no patched guest instructions or injected startup state.

At real #86 PC 0x214 opcode 0x77200104 FRDS receives prior DFM
invalid result `7ff80000000000000000000000000000` (canonical QNaN/+0)
and FPSCR `0000000000002c000000000000000000` (previous OVF|INX|INV).
Independent exact oracle and full-state observer agree on result
`7fc00000000000000000000000000000` and unchanged sticky FPSCR.
Entire 256 KiB local-store verified against pinned PT_LOAD before
execution and unchanged during this FRDS. All GPR/PC/retirement
exact, wrong expected bit rejected. Ordinary unmodified original
then executes existing supported instructions until next actual
stop #225 PC 0x408 opcode 0x77000107 FESD; retry confirms atomic
unsupported refusal. No additional unverified FRDS operation in
this prefix. Return code 1, no expected guest output, exit, frame
or FPS.

```sh
make all test-spu-frds-canonical-051 build/inspect_public_spu_frds_canonical_051
python3 tools/verify_public_spu_frds_canonical_051.py build/cellseed /path/spu_fpu.spu.elf
make build/inspect_public_spu_dfm_invalid_050
python3 tools/verify_public_spu_dfm_invalid_050.py build/cellseed /path/spu_fpu.spu.elf --boundary
```

Previous invalid DFM proof preserves its old genuine prefix with the
explicit historical boundary mode. No external ELF, SDK or game
content in patch.
