# Natural-start static4 fragment prefix (isolated 0.81)

This is the first bounded reference that begins at the genuine
start of the pinned original static4 fragment microcode without an
owned initializer prelude. Three actual instructions and their
adjacent original literal payloads execute, then an explicit stop
at actual unsupported SIN. This is a partial register-state observer,
not a complete shader binding, live RSX backend, original image,
game or FPS result.

Primary NVIDIA [NV_fragment_program](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents MOV, MAD and MUL; the pinned
[PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
identify opcodes MOV 0x01, MAD 0x04, MUL 0x02, SIN 0x23,
source types and halfword-swapped fields. This separately admitted
natural-prefix decoder requires exactly the canonical destination,
source, mask, modifier and literal-slot encodings below. It reads
and computes from actual literal words, not expected output text.
Unused literal words must be +0. The narrow observer explicitly
rejects other encodings or truncations.

## Authentic natural boundary

Original public [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA256 cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7;
FPO file offset0x20524 SHA
e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd,
ucode starts container+0x160 length0x6330 SHA
3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee.
A structural walk verifies 1150 instructions and 437 literal slots
and the exact terminal boundary. The first 112 bytes (3 instructions,
3 adjacent literals, first unsupported instruction) have SHA
fe79f94a68cbe9de94496e70d1e550d0d32b6480a1e8fc08523e683d2ef5c7e2.

- +0x00 MOV R0.x=literal.x. Instruction SHA
  bea9923ba40b7b16744138ff00bf61d59a53fc71337438765ab27b9ee24330b5;
  +0x10 literal {2,0,0,0} SHA
  2e585b4c85e2387cfb9c25028a061c6ba2aa3749f82453ffd895b5aaa393d8e4.
  First R0 mask1: (2, undefined, undefined, undefined).
- +0x20 MAD R0.z=R0.x*literal.x+literal.y. SHA
  2c1dc2802a8fa24e89c844c9311f5d0adf7414b181f9ec0c22846b2b3b4cea7a;
  +0x30 literal {0.5,30,0,0} SHA
  3a1446a763120427420fa4de68cc1f31043d6c38202f26e8e747f485cacb2814.
  Next R0 mask5: (2, undefined, 31, undefined).
- +0x40 MUL R0.xy=TEX0.xy*literal.xy. SHA
  e65b125aa8aa099f29743b88580674c02c47271f50cb24f5780a73a3fb39326d;
  +0x50 literal {720,480,0,0} SHA
  ad3f538eed76ec2ce74afa1b04f4dba15ffe18b32176492bbd6d18d82ca87e93.
  Final partial R0 mask7: (720*u,480*v,31,undefined).
- +0x60 SIN R0.z=sin(R0.z). SHA
  94b5f200798e07f8db4b4ae143dd0facabdec0de9aa0ab7c82d2477af5a1657b.
  **Unsupported:** observer stops before this actual instruction.
  No host sine substituted or output claimed.

All bytes are unchanged, including END bits. Other observed R1..3
remain entirely undefined; no other registers written by admitted
instructions. CPU uses None for undefined values. The actual
full external ELF and images are not bundled.

## Numerical domain

Bounded general admitted literal values are MOV Q8 [-2,2], MAD
multiplier Q8 [-2,2] and addend Q8 [-32,32]. Their integer product
and sum numerator magnitude with denominator 65536 is at most
512*512+256*8192=2,359,296 (<2^22), hence exact binary32
fused or unfused. MUL literals are nonnegative integers ≤1024;
TEX0.xy inputs are exact Q8 [0,1]. Each product has denominator
256 and numerator ≤262,144, exactly representable. Undefined,
NaN/infinite, non-grid, non-domain or active -0 values refuse.
No z/w inputs consulted. Independently altered legal literals
prove computation rather than a hardcoded state; bad literal values
and padding refuse.

## Proof

CPU independent rational oracle verifies all 66,049 TEX0.xy
combinations in 257x257 Q8 grid across the three immutable register
snapshots, 512 invalid single-bit header mutations, all 112
truncation lengths, domain/unused literal/changed-valid controls.
Raw Vulkan diagnostic uploads independent operand words; 2,052/2,052
actual TEX0 input words exact through identity readback. For 1,026
samples, each of three steps and each of four observed registers
is exported independently. Only the six semantically defined
register words per sample across all steps are read from R0:
**6,156/6,156 defined binary32 words exact**. Separate diagnostic
output initializes marker words for undefined lanes and never reads
them from an uninitialized shader register; 43,092/43,092 marker
words unchanged. These markers are not guest register values.
No result values uploaded from CPU and no actual full shader claim.

CPU: make -C fp-mov-reference test-natural-prefix.
Vulkan: make -C fp-mov-reference test-natural-prefix-vulkan GLSLANG=... SPIRV_VAL=...
with supporting Vulkan ICD. Add STATIC4_ELF=/path/to/pinned/static4.elf
for the external witness check. Existing FP test-vulkan includes
the new target.
