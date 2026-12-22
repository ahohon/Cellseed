# Original scope 11: isolated bounded BACK POINT POLYGON

Apply after the 0.52 private original BACK FILL POLYGON renderer.
**Scope 10 smooth polygon remains unresolved (0.53 research).** This
separate reference must not be used to skip scope10 in live ordered
original execution. The new explicit callback
`render_rsx_polygon_points` is isolated. It installs no live renderer,
changes no guest memory, GET/REF, flip, presentation or game frame.

## Observed actual input and bounded geometry

Scope 11 of the SHA-pinned published guest FIFO is primitive 10,
DRAW_ARRAYS start90/count6. After scope10 the guest explicitly resets
polygon smoothing (method0x1838=0) and selects BACK POINT (method
0x182c=0x1b00). Front mode and polygon stipple still unwritten; line
smooth/stipple explicitly disabled, width8, point size1. The original
six vertices form a strictly convex hexagon, clockwise in guest clip
space (positive turns on y-down target). Initial CCW front-face and
no culling are reference assumptions consistent with earlier references;
no general facing, point boundary-flag, culling or AA behavior claimed.

Reuse 0.52 strict VP/FP, constant, array, viewport, surface and mask
validation: 1280x720 A8R8G8B8 and Z24S8 pitches5120, A offset0/Z0x708000;
depth LESS, stencil preserved. Require positions within 1/65536px of
tenth grid, same exact convex shape as the earlier fill hexagon,
relative offsets in tenths (0,0),(1920,0),(2304,540),(1920,1080),
(0,1080),(-384,540). For this host-reference polygon POINT case, use
six width-one samples (one per source vertex). Integer-center ties
select left/top, fractional .4/.6 x selects containing pixel. For
positive tenth-grid coordinate q, this is (q-1)/10 truncated. Validate
all state and shape then stage six private samples before writes. This
is not a generalized point rasterization policy, not physical console
coverage proof. Prior fill callback and triangle/quad callbacks reject
this distinct start/state unchanged.

Independent Python oracle constructs width-one half-open squares from
actual original vertex bytes at tenth-grid screen positions, using
measured left/top-inclusive sample rule; exactly six separate samples.
Alternative floor ties shift all six samples and produce 12 RGBA
mismatches. Actual vertices select screen pixels (191,71), (383,71),
(422,125), (383,179), (191,179), (153,125). Preserve original vertex
colors. Sixth-vertex RGB control independently predicts one changed
sample on fresh clears, unchanged depth; CPU control matches. Fresh
Vulkan independently executes original guest VP/FP with native point
list for this bounded BACK POINT polygon and matches the prior pinned
isolated hash and all CPU RGBA. No Vulkan depth readback claimed, no
physical-console/RTX equivalence.

## Fresh exact result

Mesa 25.0.7 llvmpipe LLVM 19.1.7, eight subpixel bits, unchanged
pinned original external capture:

- CPU vs Vulkan: 921600/921600 exact RGBA. Independent CPU Z24S8 all
  921600 exact. Unique lit/depth writes 6, clear 921594.
- GPU RGBA SHA f2a5133e3ef3f3cf1725f5a84fbda2b413765b24cce0c35a043fa5f4d0c53abf.
- CPU BE ARGB SHA 8d472ce0c9d690b64a7d02b9ba717fca31fa59aa73d1a326c1026cc0a676c82a.
- CPU BE Z24S8 SHA 4e4bd7b221d00f8897b8835ca9ad2ff5e0c70b44f4e3113a5483bf8aecde4c78.
- Same-depth changed-color repeat blocked; 23 invalid geometry, state,
  count and start mutations preserve targets, including wrong/absent
  smooth state, near-grid perturbation and wrong BACK mode.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.52. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-polygon-points \
    test-published-private-polygon-fill test-published-private-quads \
    test-published-private-quad-strip test-published-private-triangle-fan \
    test-published-private-triangle-strip test-published-private-triangles \
    test-published-private-smooth-loop test-published-private-line-strip \
    test-published-private-lines test-published-private-points \
    test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
