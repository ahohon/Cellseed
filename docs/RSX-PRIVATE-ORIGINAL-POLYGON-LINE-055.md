# Original scope 12: isolated bounded BACK LINE POLYGON

Apply after the 0.54 private original BACK POINT POLYGON renderer.
**Scope 10 smooth polygon remains unresolved (0.53 research).** This
separate reference must not skip scope10 in live ordered original
execution. New explicit callback `render_rsx_polygon_line` is isolated.
No live renderer, guest memory, GET/REF, flip, presentation or game frame
change.

## Observed actual input and bounded geometry

Scope 12 of SHA-pinned published guest FIFO is primitive 10,
DRAW_ARRAYS start96/count6. BACK polygon LINE method0x182c=0x1b01,
polygon smooth explicitly reset at scope10 exit and no polygon stipple,
line width8 (one pixel), line smooth/stipple explicitly disabled.
Front mode remains unwritten. Original six vertices form a strictly
convex clockwise clip-space hexagon (positive turns on y-down target).
Initial CCW front-face and no culling are reference reset assumptions,
not asserted physical-console facing/boundary semantics.

Reuse 0.52–0.54 strict VP/FP, constant, array, viewport, surface and
mask validation: 1280x720 A8R8G8B8 and Z24S8 pitches5120, A offset0/Z0x708000;
depth LESS, stencil preserved. Require near-tenth coordinates within
1/65536px and exact six-point shape in tenth units: (0,0),(1920,0),
(2304,540),(1920,1080),(0,1080),(-384,540) relative to vertex0. Six
ordered perimeter edges including last-to-first; no interior diagonals.
For directed edge (dx,dy) in tenth-grid units, L²=dx²+dy², X,Y relative
pixel-center coordinates (10*x+5,10*y+5), dot=Xdx+Ydy and cross=Xdy-Ydx.
Accept axial interval 0<dot<L² (any covered endpoint tie refused).
For nonhorizontal edges require cross²<25L² (exact perpendicular tie
refused); the measured horizontal top row has -5<=Y<5 irrespective of
edge direction. Interpolate source channels rationally by dot/L² to
nearest integer, reject exact halfway values. All six segments are
validated and all 656 samples staged privately before writes. Counts in
original order: 192,68,68,192,68,68, no overlaps in this observed shape.
This is not a general line-strip/perimeter, tie or subpixel policy.

Independent Python oracle constructs width-one rectangular edges using
floating projections and perpendicular distance from the original
pinned source vertices, checks full color/depth. Opposite horizontal
bottom-row tie gives the same 656 lit count but 768 RGBA differences.
Changing last vertex RGB on fresh clear predicts 136 color changes;
actual CPU control matches and depth stays unchanged. Fresh Vulkan
executes original guest VP/FP with indexed six-edge LINE_LIST and
explicit rectangular line rasterization. Exact prior pinned GPU hash
and full CPU RGBA both verified. No Vulkan depth readback claimed, no
physical-console/RTX equivalence.

## Fresh exact result

Mesa 25.0.7 llvmpipe LLVM 19.1.7, eight subpixel bits, unchanged
pinned original external capture:

- CPU vs Vulkan: 921600/921600 exact RGBA. Independent CPU Z24S8 all
  921600 exact. Unique lit/depth writes 656, clear 920944.
- GPU RGBA SHA c2e93314366ff453a87f7668ff11da51607912abe7223f8b1154430a6dd02079.
- CPU BE ARGB SHA b6f0076caa8d180faf7adb1bd8191b4c5cf721a9e792d152b6d0ee57034e2552.
- CPU BE Z24S8 SHA a86de249b6674f3292e3f05f423fd8a73a144f106eed38140967eb11c026cade.
- Same-depth changed-color repeat blocked; 24 invalid geometry/state/
  count/start mutations preserve private targets, wrong or absent BACK
  and smooth state rejected. Prior triangle, quad, polygon fill and
  polygon point callbacks refuse this distinct scope unchanged.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.54. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-polygon-line \
    test-published-private-polygon-points test-published-private-polygon-fill \
    test-published-private-quads test-published-private-quad-strip \
    test-published-private-triangle-fan test-published-private-triangle-strip \
    test-published-private-triangles test-published-private-smooth-loop \
    test-published-private-line-strip test-published-private-lines \
    test-published-private-points test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
