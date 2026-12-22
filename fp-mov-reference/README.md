# RSX fragment programs with MOV, TEX, and bounded MUL chains

## Cellseed 0.62: exact-half literal MOV

The full unmodified 48-byte public static1 fragment microcode can be run
in the bounded offscreen reference: two H MOVs and an inline float32
constant slot, only already exact normal binary16/+0 reads.
See [complete FP provenance, verification and PNG mismatch](../docs/RSX-FP-EXACT-HALF-CONSTANT-062.md).

## Cellseed 0.61: exact-grid DP3

A bounded MOV→DP3 profile handles canonical full-float R0 dot3, including
partial masks and liveness. Exact 1/256-grid arithmetic only. An actual pinned
public static4 microcode instruction is independently extracted and replayed
in isolation; [proof and precision boundary](../docs/RSX-FP-DP3-061.md).

## Cellseed 0.60: bounded D8R8G8B8 TEX/MOV

Adds the no-alpha D8RGB888 byte-routing profile, ignoring the dummy byte.
No arithmetic precision claim. See [public observable and pairwise GPU proof](../docs/RSX-D8RGB888-060.md).

## Cellseed 0.59: bounded D1R5G5B5 TEX/MOV

Adds the no-alpha D1RGB555 byte-routing profile, ignoring the dummy high bit.
No arithmetic precision claim. See [public observable and independent GPU proof](../docs/RSX-D1RGB555-059.md).

## Cellseed 0.58: bounded RGB565 TEX/MOV

The same TEX and TEX+MOV byte-routing profiles accept packed RGB565 via the
separately verified texture decoder. This does not extend arithmetic precision
claims to packed textures: TEX+MUL/ADD with RGB565 remains rejected.
See [strict state, public observable and GPU proof](../docs/RSX-RGB565-058.md).

## Cellseed 0.24: native precision regression policy

On the user's RTX 4070, legacy strict-nearest UNORM was **116/128**, while
all 48 texture samples and measured binary32 MUL/explicit UINT8 controls
passed. A constant-output probe reproduced the UNORM difference. These are
two different reported results, not an unconditional tolerance. The
original strict-nearest replay still rejects a different byte. Use the
separate precision probe with all measured controls to classify conversion
variants; see [native evidence, reproduction and exact policy](../docs/RSX-PRECISION-024.md).
`precision_policy.py` and its CPU regression test implement that bounded
policy without introducing a permissive raw RGBA comparison.

## Cellseed 0.24: bounded ADD after MOV or TEX

The fragment decoder recognizes real `ADD` (opcode 3), after the same
initial input MOV or TEX used for MUL, when both sources read defined
R0 lanes and the program ends on a full write to R0. It uses independent
swizzles on both sources and rounded finite binary32 addition. Existing
full-register and partial MOV checks remain active. `sum_input.fcg` and
`sum_partial.fcg` are compiled by the pinned public rsx-cgc; the latter
uses a partial `.xy` MOV. The texture addition specimens are hand encoded.
Both original `.hex` outputs are checked byte-for-byte; 512 independent
MOV+ADD source expressions verify two operands, source metadata, and the
result against the source expression (including two partial MOV outputs).

The narrow renderer checks four 4×4 drawings (64/64 exact UNORM on
software Vulkan): compiled input ADD, two guest-texture ADD programs and
one changed image byte. The palette is deliberately low enough that sums
stay in [0,1], and exact integer texture sums witness actual nontrivial
addition. The CPU test also checks 65,536 swizzle pairs, signed finite
values, selected rounding ties/cancellation and undefined source lanes.
Because ADD is now a valid opcode, the earlier MUL/texture negative tests
recognize the single-bit opcode change to ADD as legal only when all
other fields satisfy the ADD profile. The remaining 222 binary non-swizzle
single-bit mutation rejections per pair of routes are retained, and the
same 222 invalid mutations in ADD are independently tested. No untested
opcodes, modifiers, additional temporaries, flow or host clipping rule is
introduced. ADD still uses the **strict-nearest** replay entry point;
the separate measured TEX+MUL precision policy is not generalized to ADD.

## Cellseed 0.23: real fragment MUL plus texture multiplication

This standalone reference now decodes two additional bounded forms from raw
guest instructions: input MOV followed by terminal MUL, and TEX followed
by terminal MUL. The final instruction writes full R0 and reads two
independently swizzled R0 operands. An initial MOV may define only some
lanes; both operands must read only defined lanes. No uninitialized data is
substituted. The previously rejected *contrast.fcg* (`c*c`) now runs through
the guest binding; the unchanged compiled `contrast.hex` is exercised by
both CPU and Vulkan. `tex2_mul.fcg` (`c.xyxy*c.yxyx`, TEXCOORD0) is another
real output from pinned rsx-cgc, with an initial partial `.xy` MOV. This
verifies a compiler optimization, not merely hand-authored bytes. Other
product variants and TEX+MUL use hand-encoded instructions.

The CPU arithmetic path rounds operands and results to finite binary32;
the narrow Vulkan reference accepts normalized outputs and rejects UNORM
rounding ties. No general RSX precision, denorm, NaN, Inf or exceptional
behavior is claimed. Negative modifiers, saturate, scale, half registers,
other temp registers, constants, flow, unset LAST or an undefined source
lane are rejected before invoking the host shader compiler. The test only
supports exactly the documented one/two-instruction terminated profiles.

`make -C fp-mov-reference test` runs the 0.23 CPU regressions: eight 4x4
draws compare generated shading to explicit rational reference values
(128/128 pixels), including an altered guest texture byte with unchanged
shader; all 65,536 pairs of source swizzles and 224 invalid singleton
mutations across two routes are checked. Additional tests verify incomplete
instructions, defined-lane masks and contradictory bindings. The Vulkan
readback comparison runs the same eight scenes via `test-vulkan`.
The optional `test-oracle` recompiles the authored Cg fixtures with the
pinned public toolchain. It also checks 512 independently compiled MUL
variants (256 per input semantic, covering each swizzle once on each side),
including two partial MOV programs from the TEXCOORD0 compiler sweep.
Examples:

```sh
make -C fp-mov-reference captures
cd fp-mov-reference
python3 -B replay.py build/captures/vp.bin build/captures/square.bind build/captures/arithmetic.bin --out square.rgba
python3 -B replay.py build/captures/vp.bin build/captures/tex2_mul.bind build/captures/arithmetic.bin --out tex2_mul.rgba
python3 -B replay.py build/captures/vp.bin build/captures/fetch_product.bind build/captures/texture-arithmetic.bin --out fetch_product.rgba
```

This remains a separate offscreen harness, not a game graphics pipeline;
no gameplay FPS or physical console rendering is inferred.

## Cellseed 0.22 texture path

The reference now binds a linear ARGB8 image from guest memory and decodes
either a terminal TEX or TEX followed by a swizzled MOV. The guest texture
state and the shader bytes independently affect the output. The original
MOV-only path and its existing compiler oracle are retained below.

The new fixture uses **hand-encoded** instructions from the
[PSL1GHT fragment microcode layout and opcodes](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56).
TEX reads TEX0.xyxy or TEX0.yxyx, samples unit 0 and writes all four R0
lanes. A clear END requires one more complete instruction, an unconditional
MOV from R0 to R0 with any of 256 lane selections and END set. The test
does not claim these encodings were generated by rsx-cgc or tested on PS3.
Both shaders and texture bytes occupy the same bounded 4 KiB local window.
The FP binding begins with the exact 60-byte sequence of methods from
[texture-reference](../texture-reference/README.md), followed by the
24-byte FP binding with 2D coordinate control. Offset, pitch and dimensions
are variable. Only nearest sampling at level zero, normalized coordinates,
clamp-to-edge, identity remap, linear ARGB8, and a single texture are
supported. A different method order, partial writes, unsupported modifiers
or an out-of-range fetch fail before invoking the worker.

Run `python -B test_tex.py` here for the CPU check. It compares three 4×4
draws with explicit color tables, covers all MOV swizzles and tests invalid
encodings, memory bounds, row padding and clamping. The CPU check uses
analytically interpolated TEX0 values. The test does not measure game FPS.

The optional Vulkan test uses the guest VP, the generated GLSL sampler
and an independent C++ decoder for the original texture commands and
memory snapshot. Only the source image is uploaded. Rebuild the worker
before using this path. From the project root run

```sh
make -C fp-mov-reference test
make -C fp-mov-reference test-vulkan
make -C fp-mov-reference captures
cd fp-mov-reference
python3 -B replay.py build/captures/vp.bin build/captures/fetch_bgra.bind build/captures/texture.bin --out sample.rgba
```

The 0.22 package originally reported CPU-only checks for this new path.
During the 0.23 reference regression its three texture draws were also
verified on Vulkan software llvmpipe with exact 48/48 RGBA8 results.

## Original 0.21 MOV-only profile

This is an isolated dual-stage graphics reference on top of the exact prior
VP-stream patch, SHA-256 `f9b7aed5e0b665b5dc4760f677a5474d3001829c93a71d253691b77fa90dc2f0`.
It makes **no change to the emulator's default build**. Neither shader stage
uses a canned SPIR-V or GLSL program. The public replay interface accepts
three capture files, not paths to shaders compiled for the host.

## What is actually executed

1. An original three-instruction VP, compiled with the public rsx-cgc, moves
   ATTR0 to position and copies or swizzles ATTR1 separately into COL0 and
   TEX0. The earlier full-precision VP MOV decoder parses a canonical guest
   upload prefix. The added linker routes the selected producer to the one
   Vulkan location used by this test. Each written lane is emitted from the
   decoded instruction, not the Cg source or its filename.
2. A short real-format guest FP binding selects a 256-byte-aligned offset in
   an immutable local-memory capture. Five different accepted microprograms
   share the same memory file: FP_ADDRESS (0x08e4, local DMA selector 1);
   TEX_COORD_CONTROL(0) (0x0b40) only for TEX0; FP_CONTROL (0x1d60, here
   0x02000440 for full-precision R0 color, two-register control, no KIL/depth).
   The host obeys the FP address from the packet. One changed address byte
   selects a different FP while leaving every shader byte unchanged.
3. Each fragment instruction is four big-endian words **with the two
   halfwords exchanged inside each word**. A full-lane MOV (opcode 1) reads
   COL0 or TEX0, has unconditional execution, and writes the result in R0.
   END/LAST is bit 0 of normalized word 0, not a second instruction. The
   translator reads the four 2-bit source selectors, including repetitions.
   Bounded CPU evaluation copies the selected sample lanes. GLSL emitted
   from the same raw instruction is compiled with glslang and checked by
   spirv-val; both resulting modules run on a Vulkan graphics pipeline.
4. Vertex positions and ATTR1 are posted through the existing 48-byte push
   convention, not a live game command ring. The synthetic fullscreen
   triangle uses screen-space (0,0), (8,0), (0,8), all with w=1. ATTR1
   provides two floats; .zw=(0,1) is the explicit host input ABI. Source
   attributes, **not** precomputed pixel colors, go to Vulkan. Smooth
   varyings at pixel centers are calculated independently by the CPU from
   the guest VP results. The actual R8G8B8A8_UNORM readback is verified per
   component against the CPU MOV, then against a separate geometric oracle.

## Evidence

Five fragment microprograms plus two vertex microprograms, all compiled
from the included Cg sources. An eighth authored fixture, contrast, was a real
two-instruction MOV/MUL **negative** control for the 0.21 single-instruction
decoder. It is recognized only by the explicit two-instruction path in 0.23,
not silently accepted as a MOV. All .hex files contain only the raw instruction
payload, not compiler/library code or game content.

| Input program | FP result on first VP | Distinguishing observation |
| --- | --- | --- |
| identity | COL0.xyzw | R follows X, G follows Y |
| swapped | COL0.wzxy | R=1, G=0, alpha follows Y |
| repeat | COL0.zzxy | R=0, G=0, alpha follows Y |
| tex_xyxy | TEX0.xyxy | R/B follow Y, G/A follow X |
| tex_wzyx | TEX0.wzyx | Expected match to swapped because the VP itself exchanges x/y on this output |
| alternate VP + identity | COL0.xyzw | R now follows Y, G follows X |
| alternate VP + tex_xyxy | TEX0.xyxy | All four channels now follow X |

At the four sample locations along either axis, X (or Y) is 1/8, 3/8, 5/8
or 7/8: expected UNORM8 levels are 32, 96, 159 and 223. The independent
fixed oracle computes no instruction fields. Across seven render runs all
112/112 pixels matched, with six distinct readbacks and the one intentional
equivalence above. The optional generator recompiles 512 Cg operand
variants (two input semantics × all 256 swizzles); source register, all four
lanes, and the compiler's input/2D metadata are checked against the source.

## Reproduce

From the tree after applying the previous FIFO patch and then this patch:
```sh
make -C fp-mov-reference test
make -C fp-mov-reference test-vulkan DEVICE_ARG=--require-cpu    # software Vulkan device
make -C fp-mov-reference test-oracle RSX_CGC=/path/to/rsx-cgc  # optional
make -C fp-mov-reference captures
cd fp-mov-reference
python3 -B replay.py build/captures/vp.bin build/captures/swapped.bind build/captures/local.bin --require-cpu --out swapped.rgba
```
For the Vulkan path, compiler/linker flags, `GLSLANG`, `SPIRV_VAL`, and
`VULKAN_LIBS` follow the other reference Makefiles. The CLI writes raw
64-byte RGBA with top-left row first; it never overwrites that output.
The upstream compiler is not needed to run the CPU or Vulkan checks against
the committed captures. Failed translation, missing compilers, validation
errors, and failed readback are errors; there is no fallback imagery.

## Boundary and primary sources

In the original MOV-only binding, only the pinned compiler's canonical one-instruction, full-register MOV is
accepted. All other FP opcodes, half results, predication, masks, constants,
negation, flow, multi-instruction sequences, other semantics, and unsupported
memory/control bindings fail before compilation. TEX0 supports only the
canonical coord-control payload (2D if the MOV consumes only .xy). A 4 KiB
window and the synthetic full-screen geometry are harness limits, not PS3
limits. The raster backend's dummy descriptor is unused: **TEX0 here means
input coordinates, not a texture lookup**. Geometry/VP and FP bindings are
two separate capture inputs, not an integrated guest draw FIFO. No actual
GCM submission, framebuffer presentation, fiber scheduling, arbitrary
interpolation equivalence, or physical RSX accuracy is established. This
is a Linux software Vulkan test, not a tested RTX run, gameplay, or FPS.
The CLI declines non-normalized samples and UNORM rounding ties; no
numerical equivalence beyond the tested sample values is claimed.

All encoding and loader references are public PSL1GHT pinned to
`fa567eca3c96464c29aecdf19424994776d5c419`:
[fragment instruction fields](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56),
[encoder/halfword ordering](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.c#L83-L157),
[FP COLOR/TEX input and output semantics](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_hal.c#L34-L80),
[VP output semantic slots](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_vp_hal.h#L55-L66),
[container and compile metadata](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_shader_program.h#L68-L120),
[public loader](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/librsx/commands_impl.h#L652-L682),
[control composition](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/librsx/commands.c#L24-L31),
and [hardware method constants](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/include/rsx/nv40.h).
These are the public toolchain's descriptions, not an official complete
PS3 hardware specification. Implementation is original, no Nova or RPCS3
code was used; external compiler and compiler source are excluded.
