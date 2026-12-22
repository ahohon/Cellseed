# Original ninth published draw: bounded private QUADS

Apply after the 0.50 private original QUAD_STRIP renderer. The new
explicit callback `render_rsx_quads` is isolated. It installs no live
GCM callback, changes no guest memory, GET/REF, flip, presentation
or game frame.

## Observed actual input and bounded geometry

Scope 8 of the SHA-pinned published guest FIFO is primitive 8,
DRAW_ARRAYS start48/count8. Unlike QUAD_STRIP this forms two independent
quads, i..i+3 for i=0,4. The measured candidate diagonal connects i and
i+2: ordered triangles (i,i+1,i+2), (i,i+2,i+3). The native Vulkan
reference expands only indices; original input arrays, VP, FP and
runtime matrix unchanged. Prior triangle/quad-strip callbacks do not
accept the new draw. This particular decomposition was earlier
corroborated with the independent public expected-image geometry in
0.36. No general/physical-console quad rule inferred.

Reuse 0.47–0.50 strict VP/FP, constant, array, viewport, surface and
mask validation: 1280x720 A8R8G8B8 and Z24S8, pitches5120, A offset0/Z
0x708000; depth LESS, stencil preserved. Point size 1, line width fixed8,
line smoothing and stipple explicitly disabled. No explicit front/back
polygon mode, polygon smoothing or stipple yet; default fill reference
assumption and existing named clear-depth1/stencil0 defaults.

Only the original eight-point integer-near geometry (<1/512px) is
admitted, relative offsets (0,0), (128,0), (0,-108), (128,-108),
(192,0), (320,0), (192,-108), (320,-108). Both original quad perimeters
self-cross. The four signed doubled-coordinate triangle areas are
-55296,+55296,-55296,+55296. Culling is disabled, use signed integer
edge weights normalized by winding. Reject covered edge ties or exact
halfway channel quantization before writes. Generate all 27648 geometric
samples in assembly order before any private-buffer change. In each
quad the later triangle overlaps 3456 samples of the earlier one,
with different color. Equal window depth 0 and LESS suppress those
6912 overlaps, leaving 20736 unique writes.

Independent NumPy oracle constructs the measured perimeter split
from actual pinned vertex bytes and inverts the floating coordinate
matrix for each triangle. It checks full RGBA/BE Z24S8, geometric counts,
overlap order and predicts 3456 changed pixels from eighth-vertex RGB
control on fresh clear with unchanged depth (actual renderer matches).
Evaluate two independent negative geometric models:

- Alternative diagonal (i,i+1,i+3),(i+1,i+2,i+3) produces 27648
  different RGBA pixels and 13824 coverage differences.
- Reversing the original two triangles in each quad preserves the same
  covered pixels but changes 6912 RGBA pixels. Coverage or depth-only
  validation is insufficient to identify the measured ordering.

Fresh Vulkan uses actual original VP/FP and original attributes with
native indexed triangle assembly; raw RGBA must match prior isolated
GPU hash and full CPU image. No Vulkan depth readback claimed, no
physical-console/RTX equivalence or generalized raster policy.

## Fresh exact result

Mesa 25.0.7 llvmpipe LLVM 19.1.7, eight subpixel bits, unchanged
pinned original external capture:

- CPU vs Vulkan: 921600/921600 exact RGBA. Independent CPU Z24S8 all
  921600 exact. Unique lit/depth writes 20736, clear 900864.
- GPU RGBA SHA 01170365e1cfa26b38584e8906d5342cb3b85afc330b72c04d2a5fc992c4210f.
- CPU BE ARGB SHA 01deb4017967e5b57c2f5242ef0a23370b9fc31004f3ff3a0566247f883131fd.
- CPU BE Z24S8 SHA 264a79e88d0da94d14e7bb3d1d1678b68df423f9f20809f87e965f9486dd7c35.
- Changed-color same-depth repeat blocked; seventeen invalid geometry,
  state, count and start mutations preserve targets. Prior list, strip,
  fan and quad-strip callbacks explicitly refuse quads unchanged.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.50. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-quads \
    test-published-private-quad-strip test-published-private-triangle-fan \
    test-published-private-triangle-strip test-published-private-triangles \
    test-published-private-smooth-loop test-published-private-line-strip \
    test-published-private-lines test-published-private-points \
    test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
