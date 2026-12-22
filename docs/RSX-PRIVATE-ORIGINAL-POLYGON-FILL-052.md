# Original tenth published draw: bounded private BACK FILL POLYGON

Apply after the 0.51 private original QUADS renderer. The new explicit
callback `render_rsx_polygon_fill` is isolated. It installs no live GCM
callback and changes no guest memory, GET/REF, flip, presentation or
 game frame.

## Observed actual input and bounded geometry

Scope 9 of the SHA-pinned published guest FIFO is primitive 10,
DRAW_ARRAYS start78/count6. Explicit BACK polygon mode FILL method
0x182c=0x1b02. Original six vertices form a strictly convex hexagon,
clockwise in guest clip space (positive turns on y-down target).
Reference initial CCW front-face and no culling assumptions select
BACK; actual front mode remains unwritten. Polygon smoothing/stipple
also unwritten. No polygon AA policy inferred. Vertex-zero fan yields
four triangles; original VP/FP, runtime constants, input arrays stay
unchanged. Prior triangle/quad callbacks do not accept this draw.

Reuse 0.47–0.51 strict VP/FP, constant, array, viewport, surface and
mask validation: 1280x720 A8R8G8B8 and Z24S8, pitches5120, A offset0/Z
0x708000; depth LESS, stencil preserved. Point size 1, line width fixed8,
line smoothing and stipple explicitly disabled. Only this BACK FILL
geometry and named reset assumptions (depth-clear1/stencil0, etc.)
qualify. No asserted general polygon/facing/culling policy.

Unlike previous integer-center scenes, two actual hexagon positions
have fractional x (806.4, 537.6). Require screen coordinates within
1/65536px of a tenth-pixel grid, and the exact six-point shape in tenth
units relative to vertex0: (0,0),(1920,0),(2304,540),(1920,1080),
(0,1080),(-384,540). All consecutive turns strictly positive. Fan pivot0
produces exact positive tenth-grid triangle areas 1036800,1451520,
2073600,414720. Pixel centers are (10*x+5,10*y+5). Use exact signed
integer edge weights and rational per-channel nearest interpolation;
reject any covered sample tie or exact halfway color-quantization.
Generate all 24880 geometric samples privately before writes, with
four triangle counts 5184,7256,10368,2072 and no positive-area overlaps.
This constrained tenth-grid host reference is not generalized fractional
rasterization; the actual fractional interpolation behavior matters.

Independent Python oracle uses actual unrounded screen coordinates
from original vertex bytes, inverts floating coordinate matrix for
each triangle and compares exact color/depth with the bounded C++
integer model. All five alternate fan pivots have the same coverage
but differ from pivot0 by 24863,19661,24821,22788,24836 RGBA pixels
respectively. Snapping both positions and interpolation to 8-bit
subpixel coordinates gives 13 mismatches even at the same coverage;
this rejects blindly conflating coverage precision with interpolant
precision. Sixth-vertex RGB control on fresh clear predicts 2072
changed pixels and unchanged depth; actual renderer matches. Fresh
Vulkan independently executes actual original VP/FP and all original
attributes with native TRIANGLE_FAN; raw full RGBA must match prior
isolated GPU hash and full CPU image. No Vulkan depth readback,
physical-console/RTX equivalence or generalized raster policy claimed.

## Fresh exact result

Mesa 25.0.7 llvmpipe LLVM 19.1.7, eight subpixel bits, unchanged
pinned original external capture:

- CPU vs Vulkan: 921600/921600 exact RGBA. Independent CPU Z24S8 all
  921600 exact. Unique lit/depth writes 24880, clear 896720.
- GPU RGBA SHA 82690a5c32ad7277c512588be44fa86a6dc69b99cb1889707515da2538be28dc.
- CPU BE ARGB SHA 6a364b2e39973e6cbf71a53875322a6ca5a8b3f65e2f2cce5ba0cedc55b68097.
- CPU BE Z24S8 SHA 33200b43556937464ea5d032d0ecf277140b7b264ed6100c6a3ec9914e9de03f.
- Changed-color same-depth repeat blocked; twenty-one invalid geometry,
  state (including wrong/absent BACK mode and polygon smooth/stipple),
  count and start mutations preserve targets. Prior triangle/quad
  callbacks explicitly refuse polygon unchanged.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.51. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-polygon-fill \
    test-published-private-quads test-published-private-quad-strip \
    test-published-private-triangle-fan test-published-private-triangle-strip \
    test-published-private-triangles test-published-private-smooth-loop \
    test-published-private-line-strip test-published-private-lines \
    test-published-private-points test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
