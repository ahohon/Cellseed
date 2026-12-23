# Bounded multi-register fragment MAX reference (isolated 0.76)

Independent source-only extension of 0.75 MIN reference. No live RSX,
physical surfaces, full original shader, game execution or FPS claim.
The primary NVIDIA
[NV_fragment_program specification](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents component-wise maximum selection. Pinned
[PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
describe halfword-swapped encoding and canonical full-float fields.

Canonical full-float unconditional MAX accepts R0..R3 as destination
and two source temporary registers, two four-lane swizzles and a
nonempty write mask. Active operands are snapshotted before the
destination changes. The same strict finite-normal/zero domain as MIN
applies: NaN, infinity, subnormal, noncanonical Python float and mixed
signed-zero ties are explicitly refused. Same-sign zero and zero versus
nonzero comparisons are verified.

The new bounded fragment path admits one to three input MOVs to
distinct R0..R3 registers from a common validated COL0 or TEX0 varying,
one original-shaped nonterminal MAX and one terminal full identity
MOV from its destination into R0. It proves all active source lanes
and all output lanes initialized, requires the identity output MOV
byte-for-byte, and validates TEX0 coordinate control against live input
reads. No arbitrary additional instructions, flow, precision modifiers
or guessed source behavior. The output MOV is equivalent to exporting
the validated MAX destination, and the original source MAX is not
altered even at its END bit. Prior MOV/MUL/ADD/TEX/DP3/FRC/MIN and
literal-half paths remain unchanged in meaning.

## Authentic witness

Original public [static3 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test3.ppu.elf)
SHA256 58056d1ab902a1f2a0889d975f9f0bb8f3b47919e6cd87f046fde0a580131848.
FPO container file offset0x2050c SHA
6a7f78154da3bbeb35d342f1554617f02af60c462d8e60653b142129e21154ce;
ucode starts container+0x180 length0x16c0 SHA
fca609d2aac86e528804d397c6c3878bec07c3bbc775b24ebd10d5834eddf00a.
The structural walk verifies 250 instructions, 114 literal slots and
the exact terminal boundary. It is not a semantic decode of the whole
shader. Three original MAX witnesses, unchanged:
- +0xb00 instruction122, 54 prior literals; R3.w=max(R3.y,R3.w);
  SHA3978a7f889828ed56b74aea2a2b97f3a1ef4563671b2b35b0b45f98bc11c02c5.
- +0xb50 instruction125, 56 prior literals; R1.w=max(R3.y,R1.w);
  SHA2576e4c835b5105f797da506c25d559f6c8d539a12e039e16e4e93e1f95acf08.
- +0x14e0 instruction229, 105 prior literals; R2.x=max(R3.z,R2.x);
  SHAf9905e0fe468bf2d3400ce95b0f226ea87fd44ad02b261a28c2c1dea652e0eb6.

Owned initializer/output MOVs isolate each unmodified MAX instruction.
Earlier actual producers are not executed. External ELF and images
are not bundled.

## Proof

Independent integer bit-order finite binary32 oracle tests 960
register/mask combinations, 16,384 random finite-normal vectors and
103 rejected singleton encoder mutations, plus undefined, domain,
mixed signed-zero, output liveness, coordinate and truncation checks.
Five software Vulkan fragment scenes give 80/80 RGBA8 exact pixels
(including the three unchanged authentic MAX witnesses and two
owned overlap/TEX0 cases). Independent raw compute dispatch verifies
20,520/20,520 result IEEE binary32 words in five cases, with independent
16,416/16,416 input identity checks including signed zero. Raw operand
buffer truncation is rejected before GPU dispatch/output. No CPU
result upload, UNORM-only arithmetic inference or physical PS3 claim.

Normal CPU: make -C fp-mov-reference test-max.
Vulkan: make -C fp-mov-reference test-max-vulkan GLSLANG=... SPIRV_VAL=...
with supporting Vulkan ICD. Optionally add STATIC3_ELF=/path/to/pinned/static3.elf
for the external witness check. Existing FP test-vulkan also exercises
the new target.
