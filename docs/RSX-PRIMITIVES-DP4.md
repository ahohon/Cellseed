# Cellseed 0.26: exact public primitives shader microcode, DP4 and direct constants

## What the real external ELF contains

The open [ps3autotests primitives test and README](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/primitives)
(pinned revision `b5cff063354cbfaa8027621f39561e4a2a1543dc`) describes its
real draw loop and coordinates/colors, but does not publish the Cg source.
Its unchanged public `primitives.ppu.elf` (196632 bytes, SHA-256
`ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b`) carries
both Cg program objects in ELF `.data`. `readelf -Ws` identifies
`_binary_fpshader_fpo_start/end` (`0x304d4..0x305a4`) and
`_binary_vpshader_vpo_start/end` (`0x305a4..0x30874`). For this exact
SHA-pinned image, they map to file offsets `0x204d4..0x205a4` and
`0x205a4..0x20874`. The bounded optional test checks the Cg container
headers/lengths and extracts only the ucode at their documented object
header offsets: FP `0xc0`/16 bytes; VP `0x280`/80 bytes. The parent ELF and
original shader data **are not distributed in this source or preview**.
The extractor requires the separately obtained public test ELF.

The real FP is one full-precision identity `MOV R0.xyzw,COL0`, and was
already decoded by the fragment reference. The real VP has five vector
instructions, scalar NOP throughout:

| Order | Decoded operation | Input/constant |
| --- | --- | --- |
| 0 | `MOV o[1].xyzw` (COL0) | `ATTR3.xyzw` |
| 1 | `DP4 o[0].w` (POSITION) | `ATTR0.xyzw`, `c[259].xyzw` |
| 2 | `DP4 o[0].z` | `ATTR0.xyzw`, `c[258].xyzw` |
| 3 | `DP4 o[0].y` | `ATTR0.xyzw`, `c[257].xyzw` |
| 4 | `DP4 o[0].x`, LAST | `ATTR0.xyzw`, `c[256].xyzw` |

The VP object names `position`, `color`, `modelViewProj` rows [0..3],
`oPosition`, `oColor`. The ELF symbols also identify the static library
entry points `cellGcmSetVertexProgram`, `cellGcmSetVertexProgramParameter`,
`cellGcmSetVertexDataArray`, and `cellGcmSetFragmentProgram`.
The next concrete shader ISA gap was consequently the direct constant bank
and `DP4` (vector opcode 7), **not additional fragment ALU instructions**.

## Implementation boundary

The standalone `vp_mov::Profile::direct_dp4_constants` accepts only
canonical vector MOV and DP4, with inactive scalar unit, validated output
masks and LAST, exactly one direct input and one direct constant for each
DP4 (either order), no undefined lanes, temporary registers, predicate,
branch, relative constant indexing, negate, or unsupported modifiers.
Direct constants are a separately defined 468-register float4 bank. DP4
reads all four swizzled input and constant lanes even when the output mask
is a single lane. The scalar result is replicated into each written lane.
The CPU reference explicitly requires each product and running sum to be
exactly representable in finite normal binary32 or zero, and rejects
inexact/arithmetic-exception paths. This conservative subset is **not** a
claim about every RSX rounding, denormal exception, or DOT accumulation
order. The dyadic fixture inputs used in the Vulkan test are exact.

The separate matrix upload decoder consumes only four consecutive float4
constants in a bounded capture: one increasing 17-word method packet or
four 5-word packets beginning at method `0x1efc` (constant load position),
whose following words carry registers starting at the provided ID. The
block cannot cross the end of the direct bank, skip/repeat rows, contain
other methods or incomplete data. This subset follows the public
[PSL1GHT parameter block writer and matrix-row loader](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/librsx/commands_impl.h#L710-L793),
[method constants](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/include/rsx/nv40.h#L5068-L5070),
[VP instruction field packing](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_vp_ucode.c#L5-L24),
[opcodes/register files](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_vp_ucode.h#L16-L67)
and [468 direct constant register limit](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_vp_hal.h#L27).
These are primary open toolchain descriptions, not an official complete
Sony RSX specification. No foreign emulator code is included.

The optional Vulkan adapter takes raw guest constant words decoded from the
capture and posts those words in a 64-byte additional vertex push constant
range after the existing 48-byte input ABI (112 bytes total). **The same
translated vertex SPIR-V is reused without recompilation** when the guest
matrix packet changes. The common previous renderer's push ABI is unchanged
when no such optional constants are supplied. The matrix-color fixture
supplies synthetic positions at ATTR0 and synthetic colors at ATTR3 with
z,w fixed to 0,1; routes POSITION and COL0; explicitly flips y for the harness
screen convention. It only renders a small offscreen triangle; no real
primitive FIFO, actual vertex array format, guest constants, framebuffer or
flip stream from executing the original ELF is present in this harness.

## Verified tests

- Authored matrix Cg (`matrix.vcg`) independently compiled by pinned public
  rsx-cgc, producing 80 bytes which match the committed author-owned hex and
  checked metadata. This uses c[0..3] in opposite DP4 source order from the
  actual external VP (c[256..259]).
- CPU test: 625 exact-rational matrix/vertex cases, 131,072 source-swizzle
  pairs across both file orders, all 15 destination masks, direct constant
  endpoint 467, missing/undefined sources (all four lanes checked),
  unsupported/arithmetic-exception/packet negatives and row-block equivalence.
- Optional external fixture: 9 vertices using the authored VP, and 9 more
  using the genuine 80-byte external VP, maintained exact independent
  transform and COL0 results. The actual 16-byte external FP decoded correctly.
- Vulkan llvmpipe LLVM 19.1.7: three 4×4 synthetic draws with each shader pair
  (authored; genuine public primitives microcode), **96/96 strict RGBA8
  pixels total**, including **48/48 from the actual shader pair**. A matrix
  x-translation alone changes clipping/covered pixels and color interpolation,
  under the same vertex SPIR-V. The orange/colored game image from the
  public `primitives.expected.png` is not used as a substitute for readback.
- No physical PS3 rendering, no RTX 4070 run of this new step, no actual
  first primitives frame, no God of War III launch or gameplay FPS.

## Reproduction

```
# CPU, author's open Cg shader (no external ELF needed)
make -C vp-mov-reference test-dp4
# Optional original shader extraction/validation requires the exact separately
# obtained public ELF; the path is the user's fixture, not distributed here.
make -C vp-mov-reference test-dp4 PRIMITIVES_ELF=/path/to/primitives.ppu.elf
make -C vp-mov-reference test-dp4-vulkan DEVICE_ARG=--require-cpu \
    PRIMITIVES_ELF=/path/to/primitives.ppu.elf
make -C vp-mov-reference test-dp4-oracle RSX_CGC=/path/to/rsx-cgc
```

The current standalone result is a validated shader milestone, **not an
executed frame of primitives**. Next integration needs the natural GCM
producer's upload/constant/FP state and actual vertex buffers (position
float and normalized color), primitive assembly, viewport/scissor/depth
and framebuffer state, and a real guest submit/flip. Public README lists
points, lines, strips, loops, triangles, fans, quads and polygons including
stipple/smooth modes; success on one offscreen triangle does not cover
these operations. Unsupported FIFO methods remain explicit blockers.
