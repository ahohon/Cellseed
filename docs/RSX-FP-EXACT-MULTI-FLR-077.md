# Bounded multi-register fragment FLR reference (isolated 0.77)

Independent extension of the 0.76 MAX reference. FLR is component-wise
floor (greatest integer less than or equal to input), not truncation,
as documented in primary NVIDIA
[NV_fragment_program](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt).
The pinned [PSL1GHT microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
identify FLR opcode 0x11 and halfword-swapped fields.

The bounded canonical full-float unconditional implementation accepts
R0..R3 destination, one R0..R3 swizzled source and nonempty write mask.
It snapshots active reads, preserves other destinations and inactive
lanes, and rejects undefined source reads. The exact numerical domain
is signed Q8 grid values in [-2,2], +0 included. Python CPU calculates
integer Q8 floor via signed Euclidean division, independent of host
floating floor; test oracle uses rational Fraction and mathematical
floor. NaN, infinity, subnormal, non-grid, values outside range and
active -0 are rejected, avoiding claims about unproven signed-zero
behavior or physical RSX precision. Inactive lane values are preserved.

The bound fragment grammar admits one to three distinct canonical
input MOVs from the same validated COL0/TEX0 varying, then
nonterminal FLR and exactly one canonical terminal identity MOV from
its destination to R0. All source and output lanes must be proven
initialized; coordinate control is checked against all initializer
reads. No arbitrary actual producer, other terminal output, control
flow, modifiers, guessed register values or broad decoder fallback.

## Authentic witness

Original public [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA256 cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7;
FPO file offset0x20524 SHA
e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd,
ucode starts container+0x160 length0x6330 SHA
3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee.
A structural walk verifies 1150 instructions, 437 literal slots and
the exact terminal boundary. Three unmodified nonterminal witnesses:
- +0x2550 instruction439, 158 prior literals, R0.xyz=floor(R1.xyz),
  SHA f2d66b57a15c6e47bd5fe987eb22b070209f27bc4ae4e397d403314c6509275f.
- +0x3b50 instruction693, 256 prior literals, R0.xyz=floor(R2.xyz),
  SHA e7c39ea8fdf62bdf622aaf95b21c71a5208da4e982d363cc5ea96c880ef36d6f.
- +0x5300 instruction962, 366 prior literals, R1.xyz=floor(R0.xyz),
  SHA 0cad2091f98573beae76ef8f17fd5a932e38dd6ac88bdf199925add6192f06b9.

The original FLR bytes remain untouched including END; owned MOV
prelude/output isolates the opcode witness. Other static4 FLR
encodings with extra unproven control/source bits are explicitly
outside this profile. External original binaries and images are not
bundled. No whole original shader or live RSX/game/physical FPS claim.

## Proof

CPU: 61,440 exhaustive destination/source/register-mask/swizzle
combinations and 16,384 deterministic random signed Q8 vectors;
113 forbidden singleton mutations plus undefined lane, output mask,
coordinate, incomplete prefix and domain refusals. Original
cross-register, masked outputs, owned alias/TEX0 fixtures:
five separate software Vulkan fragment scenes 80/80 RGBA8 pixels.
Independent raw storage-buffer input, signed Q8 generated per register
and lane, 16,416/16,416 exact binary32 identity readback and
20,520/20,520 exact selected output words across all three actual
witnesses and two owned alias/full-mask variants. Raw floor negative
values distinguish floor from truncation even where RGBA8 alone cannot.
No CPU result upload or UNORM-only inference.

CPU: make -C fp-mov-reference test-flr.
Vulkan: make -C fp-mov-reference test-flr-vulkan GLSLANG=... SPIRV_VAL=...
with supporting Vulkan ICD. Add STATIC4_ELF=/path/to/pinned/static4.elf
for the external witness check. Existing FP test-vulkan includes the
new target.
