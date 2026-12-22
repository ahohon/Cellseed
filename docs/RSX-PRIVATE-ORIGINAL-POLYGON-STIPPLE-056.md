# Original scope 13: isolated bounded BACK FILL STIPPLE POLYGON

Apply after 0.55 private original BACK LINE POLYGON. **Scope 10 smooth
polygon remains unresolved (0.53 research).** This separate reference
must not skip scope10 in live ordered original execution. New explicit
callback `render_rsx_polygon_stipple` is isolated. It installs no live
renderer or changes guest memory, GET/REF, flip, presentation or game
frame.

## Observed actual input and bounded geometry/mask

Scope 13 of SHA-pinned published guest FIFO is primitive 10,
DRAW_ARRAYS start102/count6. BACK polygon FILL method0x182c=0x1b02,
polygon smooth explicitly reset at scope10 exit; explicit stipple
method0x147c=1 and 32 actual pattern words at 0x1480..0x14fc. The
published FIFO word at byte0x498 is the contiguous 32-word pattern
packet, words at 0x49c...; exact table `row[i] == 1u << i` for all 32.
Line smooth/stipple explicitly disabled, width8, point size1. Front
mode unwritten. Original convex hexagon is clockwise in clip space
(positive turns on y-down target). Initial CCW front-face and no culling
are reference assumptions, not physical-console facing semantics.

Reuse 0.52–0.55 strict VP/FP, constant, array, viewport, surface and
mask validation: 1280x720 A8R8G8B8 and Z24S8 pitches5120, A offset0/Z0x708000;
depth LESS, stencil preserved. Require near-tenth coordinates within
1/65536px and exact six-point shape in tenth units: (0,0),(1920,0),
(2304,540),(1920,1080),(0,1080),(-384,540) relative to vertex0. Fan
pivot0 has four positive areas exactly as prior BACK FILL. For the
captured table only, use the measured top-origin row `(y&31)` and bit
`((x&31)^24)`; sample only the on-mask bits, exact integer edge weights
and nearest rational channel interpolation as in the 0.52 original
hexagon. Reject covered edge ties, exact halfway interpolation ties,
missing/disabled enable or any mismatching pattern row before writes.
Stage 782 samples, all state and geometry validated before writing.
No off-mask color or depth update. No broad mask mapping claim.

Critical distinction: the diagonal table cannot distinguish the
observed column byte-lane reversal from a row-XOR24 permutation, and
possibly others. The C++ callback refuses *every* different pattern;
full arbitrary stipple policy requires extra independent off-diagonal
pattern evidence. It does not merely hard-code a mask independent of
actual input: validate all 32 guest rows, read the actual input row
for each sample, then test the named bit.

Independent NumPy oracle extracts all 32 words directly from the raw
SHA-pinned FIFO, independently from the C++ state snapshot and renderer.
It uses the original *raw floating* screen coordinates from actual
vertex bytes, four affine triangle inverses, and the explicit decoded
mask to compare all RGBA and BE Z24S8. Per-triangle counts 164,231,323,64
(total 782). Unswapped bit lookup predicts 783 lit with 1565 differing
RGBA/coverage pixels. Row-XOR collision is explicit, proving no general
layout inference. Sixth-vertex RGB control predicts 64 changed pixels
on fresh clear and actual renderer matches, depth unchanged. Arbitrary
private color/depth sentinel control shows 782 color writes preserve
stencil byte 0x5a, while all 920818 off-mask/exterior color-depth pairs
remain byte-identical.

Fresh standalone Vulkan independently executes original guest VP/FP,
actual six attributes and native triangle fan. A separate fragment
raster-mask adapter uses the independently verified decoded 32 rows
and discards off-mask samples (no guest FP color substitution). It
matches the prior pinned isolated GPU hash and full CPU output. The
fresh 0.38 public artifact reference check also corroborates the
observed mask: 9086/9086 bounded interior ROI samples agree on mask and
within two RGB bytes (229 lit), unswapped only 8629/9086. This is a
separate lower-resolution reference with unverified capture provenance,
not an exact physical-console framebuffer. No Vulkan depth readback,
RTX equivalence or generalized stipple support claimed.

## Fresh exact result

Mesa 25.0.7 llvmpipe LLVM 19.1.7, eight subpixel bits, unchanged
pinned original external capture:

- CPU vs Vulkan: 921600/921600 exact RGBA. Independent CPU Z24S8 all
  921600 exact. Unique lit/depth writes 782, clear/masked 920818.
- GPU RGBA SHA 360ca052bc9d5d97a94d138e44d55ecdc5690237cd2aefe14a092c1298e97f21.
- CPU BE ARGB SHA 9bf6d857caa517a3d37b7d917acffa6986d0c8ac0224c3cb74470267d140914b.
- CPU BE Z24S8 SHA 1e13a924f1ec958b581e3843fd680456a393bf8b87fe130bdc1aeda876771fd2.
- Changed-color same-depth repeat blocked; 28 invalid geometry/state/
  count/start/pattern mutations preserve private targets. Prior triangle,
  quad, polygon fill/point/line callbacks reject this distinct scope.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.55. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-polygon-stipple \
    test-published-private-polygon-line test-published-private-polygon-points \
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

The earlier optional `test-published-polygon-edges` additionally takes
`PRIMITIVES_EXPECTED_PNG=/path/to/primitives.expected.png` and verifies
its pinned public hash. No implementation or live bypass of the still
unresolved scope10 smoothing behavior is admitted.
