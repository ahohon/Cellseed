# Bounded multi-register exact MAD reference (isolated 0.79)

The primary NVIDIA
[NV_fragment_program specification](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents component-wise multiply-and-add (a*b+c). The pinned
[PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
identify opcode 0x04 and the halfword-swapped encoding.

The canonical full-float unconditional three-source MAD decoder
accepts destination and three source temporary registers R0..R3,
three four-lane swizzles and a nonempty mask. Active reads are taken
from an immutable snapshot, other registers and inactive destination
lanes remain unchanged. The CPU profile explicitly accepts **only**
signed Q8 grid values in [-2,2], +0 included; undefined, NaN,
infinite, subnormal, non-grid, out-of-range and active -0 values
are refused. This avoids inferring undocumented wider RSX rounding,
denormal or signed-zero behavior.

For integer Q8 numerators A,B,C each in [-512,512], the product is
A*B/65536, and the sum is (A*B+256*C)/65536. Absolute product
numerator at most 262144, sum at most 393216 (<2^19). These
dyadic values are exactly representable in binary32, with no possible
intermediate product rounding error; final binary32 rounding also
does not alter the value. Within this bounded domain fused versus
unfused multiply/add coincide exactly (including zero cancellation).
The CPU uses integer numerators, while the independent rational
oracle explicitly verifies exact product rounding, separately
rounded sum and direct exact-total rounding.

The narrow fragment path accepts one to three distinct canonical
input MOVs from the same verified COL0 or TEX0 varying, then
one nonterminal canonical MAD followed by exactly one terminal full
identity MOV from its destination into R0. All three source roles
must be initialized for every active lane and every output lane must
be proven initialized. Duplicate destination prelude, mixed source,
truncated/extra operations, wrong export, undefined or contradictory
coord modes are refused. Existing single and two-FRC paths remain
separate. No arbitrary shader flow or register initialization.

## Authentic witness

Original public [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA256 cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7;
FPO file offset0x20524 SHA
e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd,
ucode starts container+0x160 length0x6330 SHA
3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee.
A structural walk verifies 1150 instructions, 437 literal slots and
the exact terminating boundary. Four actual nonterminal witnesses:
- +0x2c20 instruction519, 187 prior literals, R1.y=R3.x*R0.x+R3.y;
  SHA b90aeefb27bbcf7f964ebf3e83d5f086ad7e40a5aab88f75cab00e46e5cf9b1e.
- +0x2c50 instruction522, 187 prior literals, R2.w=R2.x*R3.x+R0.z;
  SHA 1381f62de35c775a7392bcedfbedf786ba334eacdbae8e04dfe28382debf8bbd.
- +0x48a0 instruction841, 321 prior literals, R3.w=R3.y*R3.w+R1.w;
  SHA f9fc48b5551530bd322b0e504ce53af58cbf52551be66d1bc5e6a944d0d1bed5.
- +0x6260 instruction1141, 433 prior literals, R0.xyz=R0.w*R0.xyz+R1.xyz;
  SHA e76e5cf51ccbd5adc49444c42c3d06b9436a939efccabcd77865374b3758e535.

All original words, including END bits, are unchanged. Owned input
MOVs/export isolate the real arithmetic shape; preceding original
producer instructions are not run. No external original ELF, images
or other data bundled.

## Proof

CPU compares 3,840 exhaustive register/mask combinations, 768
independent per-source swizzles, 16,384 deterministic random signed Q8
vectors, 729 endpoint/near-zero edge triples. 93 forbidden singleton
encoding mutations and per-role domain, liveness, coordinate and
truncation controls are rejected atomically.

Five software Vulkan fragment scenes (4 authentic isolated MAD
shapes, one owned full-mask TEX0) check 80/80 RGBA8 results. Raw
binary32 checks use 16,416 independently generated/uploaded
operand words with exact identity readback and five variants over
1,026 samples, comparing all output and preserved lanes. Three
separate compute paths: production expression, explicit GLSL
fma, and precise separate product/add. The emitted SPIR-V is checked
for Fma extended opcode in the second path and separate FMul/FAdd
with NoContraction decoration in the third, ensuring distinct
shader representations. All 61,560 selected raw words (20,520
per path) exact versus independent rational oracle.
No CPU result upload, no physical RSX timing, live shader, game or FPS
claim.

CPU: make -C fp-mov-reference test-mad.
Vulkan: make -C fp-mov-reference test-mad-vulkan GLSLANG=... SPIRV_VAL=...
with supporting Vulkan ICD. Add STATIC4_ELF=/path/to/pinned/static4.elf
for the external witness check. Existing FP test-vulkan includes
the new target.
