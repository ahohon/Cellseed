# Bounded contiguous two-FRC fragment windows (isolated 0.78)

This is the next independent reference after the single FLR operation;
not a live RSX backend. The original public static4 contains multiple
actual adjacent nonterminal FRC rows. Rather than silently inventing
producer state, the reference executes two exact decoded rows in their
original order from an owned input-register prelude and compares
**all four registers after each row**, not just final RGBA.

FRC is component-wise fractional part, x-floor(x), as described in
primary NVIDIA [NV_fragment_program](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt).
The pinned
[PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
identify opcode 0x10 and halfword-swapped fields. The new decoder
extends the existing isolated R0 FRC to R0..R3 destination and source,
nonempty masks and swizzles. It reuses the established exact signed Q8
domain [-2,2] and CPU integer remainder, preserves inactive destination
lanes and all other registers, snapshots overlapping active reads, and
refuses undefined, non-grid, nonfinite or out-of-range active values.

Grammar: one to three distinct canonical input MOVs from the same
verified COL0 or TEX0 varying, then exactly two canonical nonterminal
FRC instructions in sequence, then exactly one canonical terminal
full identity MOV from the second destination to R0. Before executing,
liveness is proven separately for each operation, with masks updated
after the first; second-row reads from lanes that were not initialized
until row one are therefore correctly admitted. Undefined active
source, incomplete final destination, duplicate or mixed varying,
wrong terminal register, additional operation, altered END, truncated
prefix and bad coordinate controls refuse. Prior single terminal FRC
and prior arithmetic paths remain unchanged.

## Authentic windows

Original public [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA256 cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7;
FPO file offset0x20524 SHA
e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd,
ucode starts container+0x160 length0x6330 SHA
3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee.
A structural walk verifies 1150 instructions and 437 literal slots and
the exact terminating boundary. It locates three contiguous windows
with no intervening constant slots:
- +0x5720/+0x5730, instructions1006/1007, same 388 prior literals,
  R0.w=fract(R0.w), R0.x=fract(R0.x);
  SHA 36000e08b084a9f9d633ed33bc6f04507c9b426b8a6758cd752f1306b201a4ad
  and a8d49880a45b06a71ad6e951de1b1b3cf641f295e864763d59499228c6c39330.
- +0x58d0/+0x58e0, instructions1027/1028, same 394 prior literals,
  R0.x=fract(R0.x), R2.w=fract(R0.z);
  SHA a8d49880a45b06a71ad6e951de1b1b3cf641f295e864763d59499228c6c39330
  and 8ab749edf0209ade26964e1b3b526d389183ff31ba811f1b74d9e08a29401476.
- +0x2b80/+0x2b90, instructions509/510, same 187 prior literals,
  R3.x=fract(R3.x), R2.w=fract(R3.w);
  SHA 8b59b15f81a62c5b08ae39748b1fbd5c288258d038ba3cb5fe1af20c1814d7df
  and 63e924be26896e774581772b4f9449bb82910259bbfe4bcf5a7ecc9dafb3c9aa.

All six rows are used byte-for-byte unchanged, including END bits.
Owned prelude and export MOVs are not part of the original windows;
they isolate original arithmetic, not overall shader behavior.
Additional owned dependent example writes R2.x from R1.w then
reads that newly initialized R2.x into R3.y, with actual intermediate
and untouched banks checked. External original binaries and original
images are not bundled. No whole original shader/game/FPS or physical
GPU/PS3 fidelity claim.

## Proof

CPU: 61,440 exhaustive register/mask/swizzle combinations; 16,384
deterministic random signed Q8 two-row sequences; 113 invalid singleton
encodings plus liveness, domain, coordinate and truncation checks.
Independent rational floor/subtraction oracle, not the production
integer remainder, computes first and second banks. Five bounded
fragment cases include all three unchanged original windows, owned
partial-register dependency and TEX0, 80/80 RGBA8 results exact.
Raw Vulkan storage-buffer proof starts from 16,416 independently
generated operand binary32 words, verifies identity readback and
compares 131,328 full-bank words: 4 windows (3 genuine, 1 owned) x
2 steps x 4 registers x 1026 samples x 4 lanes. Each dispatch executes
the translated first row alone or both rows in original order, then
exports one register with no CPU result upload. This verifies preserved
intermediate/inactive lanes and untouched registers even beyond final
visible output; raw signed negative arithmetic goes beyond UNORM proof.

CPU: make -C fp-mov-reference test-frc-pair.
Vulkan: make -C fp-mov-reference test-frc-pair-vulkan GLSLANG=... SPIRV_VAL=...
with supporting Vulkan ICD. Add STATIC4_ELF=/path/to/pinned/static4.elf
for the external witness check. Existing FP test-vulkan includes the
new target.
