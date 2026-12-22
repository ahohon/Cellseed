# Original published first POINTS scope through private CPU work buffers

Apply after the 0.42 private CPU renderer. Changes callback and optional
reference tests only, not GCM consumer. The live GCM limit remains small
(64×64), so this larger profile cannot claim a live original rendering.
Multi-draw admission, larger private allocation and whole-batch acceptance
require independent GCM work.

The original guest-published 0.32 FIFO (PUT 0x1554, GET 0x1000 at natural
stop, no accepted publication), raw FP and vertex windows are hash checked.
Select first POINTS scope only, derive actual snapshots from the observer
and its exact raw state, no other draw/flip execution. Actual ATTR0 F32×3
stride16 at local 0xa8c400 and ATTR3 normalized U8×4 stride16 at 0xa8c40c;
actual identity FP MOV COL0 at 0xa8c000, VP MOV COL0 + four DP4 instructions,
constant rows c256..259, input mask9, output mask0x25, timeout0x20ffff.
Existing 0.42 shader evaluator/profile already supports these. Original
surface A8R8G8B8 + Z24S8, 1280×720, both pitch5120, A offset0 and
Z offset0x708000; sources outside both targets. Original depth LESS,
full color mask, viewport transforms (640,360,.5;640,-360,.5).
Actual CLEAR f1/color 0x40404040; existing scoped clear-state reset
assumptions scissor4096×4096 clipped to target, depth write enabled,
Z clear1, initial stencil0 used in the isolated private test.

## Narrow new reference profile

Old cap64×64/pitch1024, exact half-integer screen centers and bounded
explicit scissor remain unchanged for owned fixtures. New profile requires
exact original dimensions/pitches/offsets and first0/count4/size5;
specifically admits clipped initial full scissor. Actual original centers
(64,666), (192,666), (64,558), (192,558) are close to integer pixel edges.
For this profile only, integer proximity <1/512px and fully contained
size5 square required. **Explicit measured llvmpipe 8-subpixel-bit host
tie rule**, negative X/Y edge inclusive: [center−3..center+1].
This rule matches all actual measured Vulkan pixels at 1280×720;
the independent public expected PNG at 720×480 instead has x span
[center−2..center+2] (25 colored pixels each). Not proven hardware PS3
tie equivalence. No general subpixel or arbitrary large-size support.

Private work buffers initialized to staged clear effects, CPU adapter
writes BE ARGB and Z24S8, preserves stencil. All state/vertices validated
before any change, no guest pointer/write. Independent geometry/depth
oracle calculates from original points, and existing unchanged Vulkan
shader path executes those actual guest attrs and microcode. Equal-depth
repeat with changed input color fully blocked; wrong size/scissor/late
non-grid vertex reject both work buffers unchanged.

## Fresh result

- Actual first POINTS CPU private RGBA vs Vulkan exact 921600/921600.
  CPU Z24S8 separately exact across all pixels; 100 lit/depth writes,
  921500 background. Vulkan depth readback not claimed.
- Vulkan RGBA SHA 375f4f92efbba622df8d1370489ce4cc16674a979cafed6e9ff13923bef3e1e7
- CPU BE ARGB SHA 265bc5723c4ce4cba3940b4bc7c37a2d7cf0dd2fa5afcce188995da741470203
- CPU BE Z24S8 SHA ed9a6e40bc54f05e344a65999a7910c46127545addc8213da6cb71d30454cc63
- Previous owned CPU adapter three exact color/depth/padding tests,
  20 unchanged rejects PASS; independent owned 16×16 Vulkan 256/256
  exact, 36 colored, complete host image 921600/921600 exact.

This is genuine original one-scope private evaluation, not accepted
original transaction, whole framebuffer, game frame, GET/flip, RTX,
or physical console comparison.

## Reproduce

Same exact original observer capture and SDK from prior checkpoint:
```sh
make -C rsx-matrix-draw-reference test-published-private-points \
    test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
Input and prior Vulkan readback hashes enforced. No external original
guest binaries or captured artifacts bundled.
