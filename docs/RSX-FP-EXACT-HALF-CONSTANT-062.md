# Complete tiny public FP program, exact-half literal MOV reference (0.62)

The standalone fragment reference now decodes a bounded two-instruction
H-precision MOV program with an inline float32 constant slot, targeting the
complete actual public `rsx_fp_static_test1` fragment microcode. This is
not the complete external ELF, its original vertex shader or full public
frame: the host render still uses our authored VP, geometry, bounded
binding and 4x4 viewport. No live GCM or game claim.

Primary bitfield definitions: [PSL1GHT fragment microcode at pinned
fa567eca](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
describe H precision, source type 2 for a constant and a subsequent
four-word float32 constant slot, each word halfword-swapped.
[NV fragment program §§3.11.4.1–3.11.4.2](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
describe binary16 and H precision with separate destination-register
precision, but do not establish exact physical RSX conversion/attribute
precision. The NV specification also describes TEX0 attribute operations
at full precision; restricting all actual reads to the exact intersection
of both precisions avoids inferring that a particular hardware rounding
rule applies.

## Exact external program

Pinned public [Cg source](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test1.cg)
SHA-256 `31d4eaaf3f104cc168a4823984b0a08887100f605c1e208a10d5300fa3f78f32`.
Its independent source expression outputs (0, TEX0.y, TEX0.x, 1).
Actual [public ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test1.ppu.elf)
SHA `1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c`.
`.data` section VA 0x30520/file offset 0x20520;
symbols `_binary_fp_shader_fpo_start`=0x30524 / end=0x30654.
Container offset 0x20524, size 0x130, SHA
`f165111b6526863508df01c673983a88de242432c6adefd1a1725777b24eedd7`.
Header eight BE words 0x1b5c,6,0x130,3,0x20,0xe0,0x30,0x100.
Complete FP microcode at container offset 0x100, length 0x30, SHA
`56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472`.
There are two instructions, not three: the last 16 bytes are the constant
slot. The first is a partial H MOV (full R0 destination) from TEX0, lanes
.yz receive TEX0.yx. Second terminal H MOV writes R0.xw from inline
constant vector (0,1,0,0). Neither instruction nor the constant slot is
modified in the optional whole-FP isolated replay. The full 48 original
bytes are passed to the actual decoder and generated Vulkan shader.
The external ELF, container, source and PNG are not redistributed.

## Accepted domain

Two canonical unconditional H MOVs into direct full R0: nonempty partial
first mask from TEX0, nonempty terminal second mask from the inline
constant source, union of masks must define all output components.
Overlapping writes follow sequential order. Swizzle fields are independent;
only actual source lanes affect the output. First mask determines TEX0
coordinate-control validation. Constant bytes are decoded as four
halfword-swapped float32 values, not packed half values or a fabricated
register; only consumed literals are validated. All actual reads must be
finite already exactly representable normal binary16 or positive zero.
Subnormals, negative zero, nonfinite, over-range or inexact half
conversions are rejected. No hardware half rounding, constant patching,
uniform addressing, source modifiers, condition flags, flow, extra
registers or general H arithmetic accepted. Host full floats preserve
the exact values in this domain without needing a half-rounding guess.
Unused literals/inputs cannot affect output. Immutable decoder state
and a fresh result tuple ensure invalid reads do not partially alter
inputs; invalid literal/state is rejected before shader compilation.
GPU check is RGBA8 output, not raw physical fp16 storage.

## Verification

- Four authored 4x4 shader variants: original-shaped expression, changed
  constants, different masks/swizzles, overlapping writes. 64/64 CPU and
  real shader-generated Vulkan RGBA8 compare to independent literal
  source expressions. Optional actual full original unmodified 48-byte
  microcode substitutes into the first 16-pixel draw; separate exact
  GPU/CPU proof, not a reconstruction of the external scene.
- 65,536 swizzle pairs, 64 complete output mask pairs, all 65,536 binary16
  encodings individually as varying and as inline float32 literal:
  61,441 accepted normal/+0, 4,095 refused per route. Additional non-half
  float32, unused lane invariance, malformed/truncated/liveness controls.
- 256 instruction-field single-bit mutations: 20 legal mask/swizzle
  variants, 236 invalid; invalid mutations also fail the bind route.
- All existing FP DP3/MOV/MUL/ADD/TEX and packed RGB regressions retained.
- The [public expected PNG](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test1.expected.png)
  SHA `7b6d05e9f08bd5de3c4a99cbec07d9e9279a50dc1ed873cf25b2ebe16de5e69b`.
  Optional exact rational normalized-center model of 720x480 output
  identifies 512 pixels whose two coordinates are exactly binary16.
  480/512 agree with nearest RGBA8 source expression, 32/512 differ by
  one byte value. Actual viewport/interpolator and endpoint conversion
  are not established by this test; the discrepancy is retained,
  not fitted away. Other non-exact-half pixel coordinates excluded.
  No public frame equivalence or physical rounding claim.

```sh
make -C fp-mov-reference test
make -C fp-mov-reference test-vulkan DEVICE_ARG=--require-cpu
# optional, independently download pinned external artifacts (not bundled):
python3 -B fp-mov-reference/public_half_constant.py rsx_fp_static_test1.ppu.elf \
    fp-mov-reference/build/worker glslangValidator spirv-val --require-cpu
python3 -B fp-mov-reference/public_half_constant_png.py rsx_fp_static_test1.expected.png
```

All GPU verification uses cloud software Vulkan. No physical PS3, RTX,
whole ELF execution or gameplay/frame claim.
