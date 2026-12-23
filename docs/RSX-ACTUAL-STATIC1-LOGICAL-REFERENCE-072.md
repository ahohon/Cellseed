# Actual static1 captured shader-pair logical offscreen reference (isolated 0.72)

This standalone optional reference uses only original guest input captured
by the explicit 0.71 diagnostic from an **attempted, rejected** publication.
It does not attach to an RSX process, change GET, consume any FIFO,
execute a guest callback or access tile storage. The existing exact
capture-time guard against compressed tile rendering remains unchanged.
Dependencies: prior 0.63 vp-mov-reference and 0.62 fp-mov-reference
exact instruction reference code, unmodified here. No live core changes.

External inputs (not bundled): independently obtained public static1
ELF from RPCS3/ps3autotests commit b5cff063354cbfaa8027621f39561e4a2a1543dc,
SHA256 1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c;
published expected PNG SHA256
7b6d05e9f08bd5de3c4a99cbec07d9e9279a50dc1ed873cf25b2ebe16de5e69b;
0.71 read-only actual trace log (external test artifact, not source).
Run make -C rsx-static1-capture-reference test-capture STATIC1_CAPTURE=... STATIC1_ELF=... STATIC1_EXPECTED_PNG=....
For a CPU Vulkan implementation, test-capture-vulkan takes the same
inputs plus GLSLANG and SPIRV_VAL; optional OUTPUT_RGBA writes the
uncalibrated logical host output, never a guest image. Pillow is used to
read the original expected PNG. No proprietary game data.

## All actual state parsed and bounded

At natural stop in 0.71, PUT=0x127c, GET=0x1000, accepted_publications=0,
actual current=0x3010127c, no callback or renderer. The reference checks
all 45 packet headers/159 words/636 bytes, including consecutive and
nonincrementing data-port distinctions; method names are from pinned
primary [RPCS3 gcm_enums.h](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/RSX/gcm_enums.h#L530-L747).
It prints all packet payloads in sequence and validates state and exact
capture hashes before constructing any standalone reference input.
Surface/viewport/scissor all 1280x720, DMA local, color A offset0x3c0000,
color pitch0x1400; depth Z24S8 offset0x780000/pitch0x1400.
Bound tile0 contains color, and comp9 Z32_SEPSTENCIL tile1 contains depth.
A logical image span is 0x384000, less than the recorded per-buffer
allocation0x3c0000. These are **not** a proof of linear physical addressing
or the layout of the compressed/tiled memory. Only fresh detached logical
host attachments are used. Actual blend disabled, depth test LESS,
clear color 0x20202020, clear depth max from raw command0xf1;
stencil clear bit not set, no stencil behavior is asserted.
Draw is mode5 TRIANGLES, six actual vertices. End reference token1
is metadata only, not a completed flip.

VP96B SHA263b2000a7513eba69da0133dd1406d985703d580e4963eba7675242020323c4
and FP48B SHA56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472
match original ELF containers byte-for-byte, no byte swap.
Vertex144B SHAa3f1a2b969e6a3d8d636b38c50f62a5ee9735380ba463022b655caefe78cd11f,
six interleaved records: float3 position, white normalized U8x4 color,
float2 texture coordinate, actual stride24. VP reads input0/1/2 and
original matrix constant256..259, all sixteen live words including
negative zero and non-Q8 coefficients. Exact rational independent oracle
finds clip position z=-w, w=1 and unchanged square x/y;
72/72 CPU VP POSITION/COL0/TEX0 words match the existing exact VP
instruction evaluator. Four malformed worker inputs and five corrupted
capture-log copies fail without output/admission.

## Detached logical GPU comparison

Uses unmodified actual VP/FP instructions translated by the existing
reference decoders. Only the host ABI adapter is new: actual six
vertices and matrix, matching logical viewport, clip transform
Y inversion and Z [-w,w] to [0,w]. Vulkan fresh RGBA8 and D24S8
attachments use explicit reference depth write, depth compare LESS and
clear; no actual guest physical depth/compression/stencil behavior is
inferred. Software Vulkan llvmpipe LLVM19.1.7 provides independent
graphics execution. The physical PNG resolution (720x480) is not
assumed to be a particular resampling of the logical 1280x720 surface.

Exact mathematical half-representable normalized sample-center domain:
4096/921600 logical pixels. Current exact FP evaluator accepts these,
not the remaining 917504. Original full translated host shader output
has exact RGBA8 match at all 4096 admitted math-oracle samples; the rest
of the full host image is explicitly **uncalibrated**. Raw GPU
interpolation probes use bytes from encoded IEEE words (not an in-shader
comparison): joint exact U/V words 0/4096, U exact3584, V exact0, max
word difference9. Independent GPU host binary16 packing probe (raw bytes
with host comparison) yields exact mathematical UV values at 4096/4096.
This is explicitly not a measured PS3 interpolation/rounding rule.
Logical D24 depth sample values 921600/921600 zero exact, copied
depth aspect in Vulkan X8_D24_UNORM_PACK32 representation, unused X8
ignored, canonical BE24 sample hash; no guest tile bytes. See primary
[Vulkan buffer-image copy aspect representation](https://registry.khronos.org/vulkan/specs/latest-ratified/html/vkspec.html#copies-buffers-images).

Actual uncalibrated full host logical color SHA256
243ec5de027a6d7d123841bc9ba3e00d6d261c5360745e476e2aceaad1425f9b.
Canonical logical D24 sample SHA256
822e3a311bc34185394aeb709bb83310f1243089b95cdadc218eee179b1d6f78.
Public 720x480 direct normalized center model has 512 eligible samples,
480 exact, 32 differ by 1; retain mismatch, no fitted calibration.
An annotated evidence PNG is a separately delivered private artifact,
not a public source asset and not a PS3/game frame.

The capture-only first unsupported packet is 0x194 DMA_COLOR_A at IO0x1000,
because raster/surface execution is deliberately excluded. In the old
separate raster scalar whitelist, the first absent scalar state among
these otherwise recognized packets is method0x310 BLEND_ENABLE=0 at
IO0x1104; later TEX_COORD_CONTROL0=1 at0x120c also needs bounded
validation. Neither is permission to bypass physical tile/compression
guard or advance live GET. No live output, callback, present or FPS claim.
