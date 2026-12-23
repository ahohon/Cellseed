# Bounded multi-register fragment MIN reference (isolated 0.75)

Independent source-only extension of 0.74 fragment reference, no live
RSX or physical surfaces, no full original shader/game execution. MIN
is component-wise operand selection described in primary NVIDIA
[NV_fragment_program §3.11.5.17](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt).
Pinned [PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
describe halfword-swapped encoding and canonical full-float fields.
The new isolated reference accepts R0..R3 full-float unconditional
MIN, distinct destination and two source temporary registers, two
four-lane swizzles and nonempty write mask. It snapshots all active
source operands before any overlapping masked destination change.
Finite normal binary32 and zero only; no NaN/infinity/subnormal or
noncanonical Python float, and opposite signed-zero tie is refused
rather than inventing physical precision behavior. Same-sign zero
ties and selection against nonzero finite values are exact.

The fragment path admits **two or three distinct register input MOVs**
followed by terminal MIN to R0. All initializers use the same validated
COL0 or TEX0 varying, canonical full-float encoding, partial masks
allowed only if liveness proves each active MIN source and every final
R0 output lane. The original MOV decoder is reused after removing only
validated temporary destination bits. Unsupported duplicate destination,
mixed semantics, missing/undefined sources, other terminal destination,
flow/precision/modifiers, incomplete or overlong register prelude
are explicit errors. Existing MOV/MUL/ADD/TEX/DP3/FRC/H-literal paths
are not weakened. TEX0 coord-control is checked against all live
initializer reads, not guessed from a single register.

## Authentic witness

Original public [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA256 cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7;
FPO container file offset0x20524 SHA
e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd,
ucode starts container+0x160 length0x6330 SHA
3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee.
Structural walk only (not whole semantics) proves 1150 instructions,
437 literal slots, exact terminal boundary. Three actual MIN witnesses:
- ucode+0xb20, instruction123 (55 prior literals), R0.w, R1 identity,
  R2 identity, SHA 56d99a980f078d68d45edf1ad6888b7b1961bd85754c2bf917ca67ef7a553a27.
- ucode+0xb90, instruction129 (56 prior literals), R0.x, R1 identity,
  R2.y replicated, SHA 6bd1bbdd7d5516c229ff31701aeb2da4cc522815114fe2758604de17a0326a53.
- ucode+0x1750, instruction268 (105 prior literals), R0.x, R3.w replicated,
  R0 identity, SHA 9d2aba6cecd1332e5559136f59a825f47a5d6623ec98435b27bb5dc228f8832e.
All nonterminal original instructions decoded untouched. Isolated
reference changes only END bit, not original ELF or source. Earlier
original producer instructions are **not executed**: owned initializer
MOVs are used only to exercise the exact real instruction shapes.
No original external assets are bundled.

## Proof

CPU independent IEEE finite bit-order selection oracle (does not call
production float comparison): 960 register/mask combinations and
16384 randomly selected finite-normal vectors with masks/swizzles,
103 invalid singleton bit mutations; explicit domain, undefined,
mixed zero, liveness, source-coordinate, prefix/truncation atomics.
Five separate Vulkan fragment scenes (80/80 RGBA8 exact) including
both genuine R0.w/R0.x opcodes, two temp sources, partial MOV, overlapping
destination and TEX0. Independent raw Vulkan compute dispatch using
the same translated MIN statement, independently generated binary32
raw finite normal operand buffers of varied exponents/signs, repeated
equal ties and signed zero/nonzero cases. No CPU result upload, no
texture or UNORM dependency. The generic 0.74 raw dispatch harness is
extended by an optional exact-size raw operand storage buffer; existing
generated-input FRC mode is unchanged. Four identity control dispatches
verify all 16,416 uploaded operand words exact, including signed zeros.
A preliminary separate identity probe of shader-generated literal
branches showed host compiler signed-zero folding; it was not treated
as MIN behavior. The final raw-buffer input avoids that ambiguity.
All 1026 x4 selected raw binary32 words in each of five variants
(20,520 total) match, including all three actual opcode witnesses,
other destination registers and zero vs nonzero selection.

Normal CPU: make -C fp-mov-reference test-min.
Original witness optionally STATIC4_ELF=/path/to/pinned/static4.elf.
Vulkan: make -C fp-mov-reference test-min-vulkan GLSLANG=... SPIRV_VAL=...
with supporting CPU Vulkan ICD.
