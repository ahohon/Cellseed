# Original seventh published draw: bounded private TRIANGLE_FAN

Apply after the 0.48 private original TRIANGLE_STRIP renderer. The new
explicit callback `render_rsx_triangle_fan` is isolated. This patch
installs no live GCM callback and changes no guest memory, GET/REF, flip,
presentation or game frame.

## Observed actual input and bounded geometry

Scope 6 of the SHA-pinned published guest FIFO is primitive 7,
DRAW_ARRAYS start32/count8. Fan assembly anchors every triangle at
vertex0 and connects consecutive rim pairs, producing six triangles
from all eight original vertices. Reuse 0.47/0.48 strict private
VP/FP, constant, array, viewport, surface and mask validation:
1280x720 A8R8G8B8 and Z24S8, pitches5120, A offset0/Z0x708000; depth
LESS, preserve stencil. Point size 1, line width fixed8, line smoothing
and stipple explicitly disabled. No explicit front/back polygon mode,
polygon smoothing or stipple yet; narrow default fill reference model
and the existing named clear-depth1/stencil0 defaults.

Only the original eight-point integer-near geometry (<1/512px) is
admitted, relative offsets (0,0), (128,0), (0,-108), (128,-108),
(192,0), (320,0), (192,-108), (320,-108). Assembled triples are
(0,i,i+1) for i in [1,6], signed doubled-coordinate areas
-55296,55296,82944,0,-138240,55296 respectively. The fourth triple
is exactly collinear and emits no samples; any unexpected area
(including another zero area) refuses the profile. For the other five
triangles use the signed integer edge weights normalized by winding.
Culling is disabled in this reference profile. Any boundary tie or exact
halfway channel quantization rejects before writes. Generate all 48384
geometric samples privately before the first write. Geometric counts
6912,6912,10368,0,17280,6912; actual unique writes in assembly order
6912,3456,6912,0,9504,1976. Equal window depth 0 and LESS suppress
19624 overlaps (19612 conflicting colors), leaving 28760 unique writes.
No general degenerate, tie or fan geometry behavior inferred.

Independent NumPy oracle inverts the floating coordinate matrix for
each nondegenerate triangle from original captured vertex bytes,
checks observed degenerate index, geometric/unique/overlap counts and
full RGBA/BE Z24S8. Changing only eighth vertex RGB on fresh clear
predicts 1976 changed pixels and unchanged depth; actual private
renderer independently matches. Fresh Vulkan executes the actual
guest VP/FP and all original attributes using native TRIANGLE_FAN;
full raw RGBA must match both prior isolated GPU hash and full CPU
image. No Vulkan depth readback claimed, no physical-console or RTX
equivalence.

## Fresh exact result

Mesa 25.0.7 llvmpipe LLVM 19.1.7, eight subpixel bits, unchanged
pinned original external capture:

- CPU vs Vulkan: 921600/921600 exact RGBA. Independent CPU Z24S8 all
  921600 exact. Unique lit/depth writes 28760, clear 892840.
- GPU RGBA SHA 99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34.
- CPU BE ARGB SHA edd0deb65a827fb92524080338dab60444f5ab759f65b7d31fe1679068b30827.
- CPU BE Z24S8 SHA ffac00585b7b40197d97d3894756926a845ff3d75dda560286fc851d6763c772.
- Changed-color same-depth repeat blocked; fifteen invalid state,
  geometry, count and start mutations preserve targets. Prior list and
  strip callbacks explicitly reject the fan unchanged. Eighth-vertex
  RGB control on fresh clear changes 1976 pixels, depth unchanged.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.48. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-triangle-fan \
    test-published-private-triangle-strip test-published-private-triangles \
    test-published-private-smooth-loop test-published-private-line-strip \
    test-published-private-lines test-published-private-points \
    test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
