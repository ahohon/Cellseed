# Two isolated guest-published polygon scopes

Apply after the 0.30–0.36 standalone matrix bridge, points, triangles,
lines and quads patches. Use the same hash-checked guest-published but
unconsumed 0.32 FIFO. No GCM integration, real guest surface writes,
GET advance or display flip. Each scope independently renders the
original captured input to a 1280×720 RGBA8/D24S8 reference image.

* Scope 9 (RSX primitive 10, original vertices 78–83): actual back
  polygon mode FILL (method 0x182c = 0x1b02). Vulkan triangle fan
  around original vertex zero, using all six original guest vertices.
  No synthetic geometry or modified vertex order.
* Scope 11 (RSX primitive 10, original vertices 90–95): actual back
  polygon mode POINT (0x182c = 0x1b00), polygon smooth explicitly
  disabled after the intervening scope 10, point size explicitly 1.
  Under the bounded unclipped convex polygon profile, Vulkan point
  list with the six original vertices and actual guest point size.

The worker additionally verifies original guest clip-space winding is
clockwise (negative consecutive turns), strictly convex for the fixed
hash-checked hexagon, w=1, z=-1 and x,y in clip interior. Under presumed
initial CCW front-face and no culling this selects guest BACK polygon
mode. Neither front-face nor culling is guest-programmed in this capture;
these are reference reset assumptions consistent with the earlier
probes, not general GPU compatibility claims. No polygon smooth/stipple
is active for either supported scope. Actual guest translated VP/FP,
matrix, ATTR0/3 and viewport remain unchanged. Other deferred state
remains unexecuted. Scope 10 smooth fill, scope 12 polygon lines,
scope 13 polygon stipple, and scope 3 smooth line loop are left
unsupported instead of approximating their semantics.

## Independent public expected image evidence

The same original public ps3autotests primitives expected PNG (pinned
SHA, 720×480) independently corroborates the fan pivot choice and
point mode. Its capture provenance is not established by this probe;
its alpha is opaque while actual captured guest colors contain
alpha zero. Compare RGB only, evaluate the candidate geometry at the
reference's own pixel centers; no resize of the standalone Vulkan
output. As in 0.36, comparison is of each polygon's bounding ROI with
2px edge exclusion and a *separate* public-artifact numeric residual
threshold (within two bytes per RGB channel); this does not change
the 1280×720 standalone oracle.

The logs report the fan-pivot number as `diagonal` (reuse of the quad
oracle's candidate-label field).

| Scope 9 fan pivot | Within 2 bytes / eligible ROI samples | MAE |
|---|---:|---:|
| 0 (chosen) | 9086/9086 | 0.342288 |
| 1 | 1715/9086 | 54.661579 |
| 2 | 3118/8756 | 51.325085 |
| 3 | 1715/9086 | 42.455329 |
| 4 | 2213/9086 | 56.227004 |
| 5 | 1698/8756 | 40.872022 |

All five alternatives are decisively rejected by the public reference.
For scope 11 the public expected RGB image contains exactly one point
of the appropriate color near each of the six analytically projected
vertices (6/6 colors exact), with 11836 certain outside-candidate ROI
pixels exactly clear.

## Actual independent standalone Vulkan validation

Fill uses the existing analytic triangle oracle (same near-edge band,
constant lanes exact, and existing isolated-scene interpolation
bounds). Scope 11 point coverage uses a width-one square around each
independently projected vertex. Each candidate set may include several
pixels near the edge; require exactly one non-clear pixel per source
vertex and exact RGBA of that vertex. Every other pixel (including
unused candidate pixels) must be clear. No alpha or numeric tolerance.
The public expected file is not accessed while computing the Vulkan
image's expected pixels. Deliberate alternative fan and missing point
negative tests reject.

Fresh llvmpipe LLVM 19.1.7, 8 subpixel bits:
* Scope 9: four nondegenerate triangles, 24869/24869 strict-nearest
  certain interiors, 896712 certain exterior exact clear, 19 edge-band
  checked, 24880 colored, 921600/921600 validated.
  Raw SHA: 82690a5c32ad7277c512588be44fa86a6dc69b99cb1889707515da2538be28dc.
* Scope 11: 6/6 exact colors and occupancy, 921580 exterior clear,
  all 921600 pixels validated (14 remaining candidate pixels clear).
  Raw SHA: f2a5133e3ef3f3cf1725f5a84fbda2b413765b24cce0c35a043fa5f4d0c53abf.

Ten of fourteen actual guest-published scopes independently validated
under the named reset/raster assumptions. No complete guest frame,
surface rendering, display or Windows RTX/physical PS3 comparison.

## Reproduce

Same exact inputs and tools as 0.36; refer to prior checkpoint recipe
for immutable ELF observer capture, SDK and public expected PNG.
Optional test target:

```sh
make -C rsx-matrix-draw-reference test-published-points \
    test-published-triangles test-published-lines test-published-quads \
    test-published-polygons \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin \
    PRIMITIVES_EXPECTED_PNG=/path/to/primitives.expected.png
```

All external inputs hash checked and not included in this source patch.
