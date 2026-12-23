# Bounded contiguous MAD/FRC fragment window (isolated 0.80)

Independent source-only extension of 0.79 MAD and 0.78 two-FRC
reference paths. No arbitrary shader compiler, live RSX backend,
original full shader/game or physical precision/timing claim.

Primary NVIDIA [NV_fragment_program](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents component-wise MAD (a*b+c) and FRC (x-floor(x)).
Pinned [PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
identify opcodes 0x04 and 0x10 and halfword-swapped fields.

The bounded grammar admits one to three distinct canonical input
MOVs from the same validated COL0/TEX0 varying, then exactly one
canonical nonterminal MAD and one canonical nonterminal register FRC,
then exactly one full terminal identity MOV from the FRC destination
to R0. It proves all three source roles of MAD live, updates
destination masks, then proves every active FRC read and every final
output lane live. Duplicate/contradictory inputs, undefined lanes,
modified END, wrong export, extra operations and truncation refuse.

The previously verified exact signed Q8 MAD inputs in [-2,2]
calculate exact Q16 results as integer numerators, with magnitude
up to six and provable fused/unfused equivalence. FRC still requires
signed Q8 in [-2,2]. **When FRC actually consumes a lane newly
written by MAD, that precise lane is checked dynamically and
non-Q8 or out-of-range values are explicitly refused.** Unconsumed
MAD results outside the narrower FRC domain remain exact and
unchanged. No rounding, truncation, clamping or inventing a wider
FRC domain to continue. Original input bank is immutable, including
on rejection. MAD non-domain and FRC original non-domain reads
retain prior refusal rules.

The CPU reference enforces these domains. GLSL is an isolated
diagnostic translation, not a way to admit arbitrary user input:
all exact fragment input samples and raw operand banks in the
Vulkan tests are preflighted through the CPU domain checks before
dispatch. Invalid consumed-domain cases are tested as CPU refusals,
never reported as GPU successes. Prior single MAD/FRC and adjacent
two-FRC grammar remains separate.

## Authentic window

Original public [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA256 cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7;
FPO file offset0x20524 SHA
e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd,
ucode starts container+0x160 length0x6330 SHA
3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee.
A structural walk verifies 1150 instructions and 437 literal slots
and the exact terminal boundary. It locates the two contiguous
unmodified rows, instructions841/842, both with 321 prior literal
slots and no intervening literal:
- +0x48a0 MAD: R3.w=R3.y*R3.w+R1.w;
  SHA f9fc48b5551530bd322b0e504ce53af58cbf52551be66d1bc5e6a944d0d1bed5.
- +0x48b0 FRC: R0.x=fract(R0.x);
  SHA a8d49880a45b06a71ad6e951de1b1b3cf641f295e864763d59499228c6c39330.

These authentic rows have no dependency on each other: MAD writes
R3.w, FRC reads/writes R0.x. Raw checks verify both banks despite only
R0 being final visible export. Earlier original producer state is
not inferred; owned MOV prelude and output isolate original
arithmetic. All original row bytes including END are untouched.
Separate owned true dependency: MAD writes newly defined R2.x,
then FRC consumes it to newly define R3.y. Exact valid subset and
invalid consumed 1/65536 (not Q8) and six (out of [-2,2]) explicitly
tested. The same wide values in an unconsumed authentic MAD
destination are preserved, not rejected. External original binaries
and images are not bundled.

## Proof

CPU compares both intermediate full banks for 16,384 deterministic
random exact-input sequences; 13,534 legal, 2,850 dependent-domain
refusals independently predicted by rational oracles. Explicit
dependent liveness, unchanged outside domain, Q16/range, undefined
inputs, coordinate, terminal and truncation cases pass.
Four software Vulkan fragment scenes (2 authentic isolated window
fixtures, 2 owned true dependencies including TEX0) 64/64 RGBA8
exact. Each raw case has independently generated/uploaded operand
banks with all 16,416 identity words exact (32,832 across two).
Complete intermediate raw IEEE binary32 proof verifies 65,664 words:
two windows x two steps x four registers x 1026 samples x four
lanes, including inactive and unconsumed wide results. No CPU
result upload. Each dispatch executes the first row alone or
both in original order and exports one register for comparison
against independently calculated rational oracle.

CPU: make -C fp-mov-reference test-mad-frc.
Vulkan: make -C fp-mov-reference test-mad-frc-vulkan GLSLANG=... SPIRV_VAL=...
with supporting Vulkan ICD. Add STATIC4_ELF=/path/to/pinned/static4.elf
for the external witness check. Existing FP test-vulkan includes
the new target.
