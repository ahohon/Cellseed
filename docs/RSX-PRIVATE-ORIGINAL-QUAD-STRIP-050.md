# Original eighth published draw: bounded private QUAD_STRIP

Apply after the 0.49 private original TRIANGLE_FAN renderer. The new
explicit callback `render_rsx_quad_strip` is isolated. This patch
installs no live GCM callback and changes no guest memory, GET/REF,
flip, presentation or game frame.

## Observed actual input and bounded geometry

Scope 7 of the SHA-pinned published guest FIFO is primitive 9,
DRAW_ARRAYS start40/count8. Three quad-strip groups i..i+3 for
 i=0,2,4. The measured candidate diagonal connects vertices i+1 and i+2:
ordered triangles (i,i+1,i+2), (i+1,i+3,i+2). The native Vulkan reference
expands only indices; original input vertex arrays, VP, FP and runtime
matrix unchanged. The previous triangle-strip and list callbacks are
not widened. A standalone distinct entrypoint preserves the original
primitive's validated start and shape. This decomposition was earlier
corroborated with the independent public expected-image geometry in
0.36; no physical-console rule is inferred.

Reuse 0.47–0.49 strict VP/FP, constant, array, viewport, surface and
mask validation: 1280x720 A8R8G8B8 and Z24S8, pitches5120, A offset0/Z
0x708000; depth LESS, preserve stencil. Point size 1, line width fixed8,
line smoothing and stipple explicitly disabled. No explicit front/back
polygon mode, polygon smoothing or stipple yet; narrow default fill
reference assumption and existing named clear-depth1/stencil0 defaults.

Only the original eight-point integer-near geometry (<1/512px) is
admitted, relative offsets (0,0), (128,0), (0,-108), (128,-108),
(192,0), (320,0), (192,-108), (320,-108). The six triangles have
absolute doubled-coordinate area 55296. As in earlier measured
triangles, culling is disabled, use signed integer edge weights
normalized by winding; exact edge/halfway quantization ties refuse
before writes. Generate all 41472 geometric samples privately in
assembly order. Two triangles each have 4608 already-covered conflicting
samples; equal window depth 0 and LESS suppress those (observed
ordered overlap semantics), leaving 32256 unique writes.

Independent NumPy oracle constructs the same candidate perimeter
split from actual vertex bytes, inverts the floating coordinate
matrix for each triangle and checks counts plus full RGBA/BE Z24S8.
Explicitly evaluate the alternative diagonal split (i,i+1,i+3),
(i,i+3,i+2): it gives exactly the same coverage but **32237 different
RGBA pixels**. Thus density/count-only validation is not sufficient
to establish the measured decomposition. Eighth-vertex RGB control
on fresh clear independently predicts 6891 changed pixels; actual
renderer matches and depth stays unchanged. Fresh Vulkan executes
actual original VP/FP with native indexed triangle assembly; raw RGBA
must match both prior GPU hash and full CPU output. No Vulkan depth
readback, physical-console/RTX equivalence, or generalized quad-strip
raster policy claimed.

## Fresh exact result

Mesa 25.0.7 llvmpipe LLVM 19.1.7, eight subpixel bits, unchanged
pinned original external capture:

- CPU vs Vulkan: 921600/921600 exact RGBA. Independent CPU Z24S8 all
  921600 exact. Unique lit/depth writes 32256, clear 889344.
- GPU RGBA SHA 77aa7c6deed50c04a625347808e29324b49369edf0fddc611cbe91c60d8d73d5.
- CPU BE ARGB SHA 1649a43c63d00c17a58ac122a6a2ad909566e7ce1fc67432b534131384bc95dd.
- CPU BE Z24S8 SHA bf93fde5e1e25f77a4e37622ca8f4f09d2fc4b42336b6b90959295bf556b141e.
- Changed-color same-depth repeat blocked; sixteen invalid geometry,
  state, count and start mutations preserve targets. Prior list, strip,
  fan callbacks explicitly refuse quad-strip input unchanged.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.49. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-quad-strip \
    test-published-private-triangle-fan test-published-private-triangle-strip \
    test-published-private-triangles test-published-private-smooth-loop \
    test-published-private-line-strip test-published-private-lines \
    test-published-private-points test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
