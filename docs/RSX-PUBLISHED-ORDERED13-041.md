# Incomplete ordered13 host attachment replay

Apply after the 0.30–0.40 optional references. This adds a second
ordered diagnostic, preserving the original 0.39 ordered12 target.
The exact same immutable original public guest-published 0.32 FIFO
(guest PUT advanced, consumer GET not advanced), captured real VP/FP,
matrix, ATTR0/3 and per-draw state snapshots are used. Scope 3 smooth
LINE_LOOP is now included in original FIFO order using the already
separately validated 0.40 explicit Vulkan rectangular-smooth pipeline.
Scope 10 smooth polygon remains unsupported and **explicitly skipped**.
No guest local-memory write, real RSX render integration, GET advance,
GCM flip or presentation. This is not a complete PS3 or game frame.

One shared Vulkan RGBA8 and D24S8 surface for all thirteen actual draws
(sequence 0–9,11–13), CLEAR color/depth once, then twelve LOAD passes
with color+depth STORE. Device requests all explicit required line
extensions/features, including smoothLines only for ordered13.
Reference reset, depth LESS, no blend/cull, scissor, geometry and
textureless fragment profiles remain bounded as before. No actual
execution of deferred state effects. The new target verifies all
thirteen isolated SHA-256 image references exactly; masks are disjoint
(asserted explicitly). CPU union is an independent expected image
only; actual saved image comes from real ordered Vulkan draws on
the persistent host attachments. Compare every pixel and RGBA
channel exact, not a screenshot collage.

Fresh test-only magenta POINTS witness and separate fresh-depth
positive control (100 colored) from 0.39 remain. The ordered13 mode
adds another test-only witness, re-rendering scope 3 at its exact
depth with magenta opaque fragment output; retained LESS depth blocks
every pixel. In a separate fresh attachment the same test-only
loop draws 1174 colored pixels of which 1171 have fractional alpha.
Neither witness forms part of the actual guest-input result.
The separate 0.40 smooth loop test also reruns its independent
analytic coverage and original zero-alpha checks and opaque-alpha
witness; it is not replaced by the composite hash test.

## Actual fresh llvmpipe LLVM 19.1.7 results

| Diagnostic | Actual result |
|---|---|
| Ordered12 compatibility | 921600/921600 exact RGBA8, 156425 colored, 765175 clear, original SHA 78517e6b788b00a6eab0a07b563680d132146485f4afc78900b07aaae2d0e201 |
| Ordered13 | 921600/921600 exact RGBA8, 157599 colored, 764001 clear, SHA 51c71668a49271b597f680260ff0b800330388dae5114e78d28a3bc601e51c6b |
| Depth witnesses | both blocked exactly; fresh POINTS 100 colored; fresh smooth loop 1174 colored, 1171 fractional alpha |
| Independent scope3 | 921600/921600 original valid, 1153/1153 strict-nearest interiors, all 1174 actual colored alpha zero; opaque witness independently validated |

Full test suite for these three diagnostic targets exited 0.
Thirteen of fourteen scopes now in one actual host color/depth image.
No full guest framebuffer, GET/flip or RTX/Windows comparison.

## Scope 10 coverage study (unresolved, not GPU code)

[Raised by OpenGL polygon antialiasing](https://registry.khronos.org/OpenGL/specs/gl/glspec30.pdf#page=149):
an analytically appealing candidate is fragment coverage determined by
the polygon intersecting the pixel square; color averaged over that
covered region. It is not proven that actual RSX implements this exact
reference rule. In a separate non-rendering research script,
`polygon_smooth_research.py`, use the six actual scope10 input vertices
projected at the independent pinned public expected PNG resolution
720×480. Clip each triangle fan component to the pixel's square, sum
coverage and area-weighted affine RGB integrals. This accounts for
internal fan diagonal intersections without treating internal edges as
outer silhouette. Compare to the published smooth polygon ROI.

Measured: public actual colored 9404, candidate positive-area colored
9432; all 9404 actual pixels included, 28 extra all with computed
coverage 0.033333084..0.033335110, smallest observed lit coverage
0.133332907. Of actual pixels 9350/9404 within two RGB bytes, maximum
4.687257. Among partial-coverage actual pixels 162/172 within two bytes,
maximum 3.324058. These concrete mismatches and opaque public alpha
mean the model is **not exact**. No chosen threshold or spread of
color tolerance makes it an established guest raster model; quantized
coverage/centroid/interpolation and external boundary handling need
further independent evidence. The research script is not a passing
render diagnostic and cannot create an image. Scope10 stays skipped.

## Reproduce

Same exact captures/tools as 0.40, see prior recipe for immutable ELF
observer, SDK, expected image. To validate independently and retain
only ordered13 image:

```sh
make -C rsx-matrix-draw-reference test-published-smooth-loop \
    test-published-ordered \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin \
    PRIMITIVES_EXPECTED_PNG=/path/to/primitives.expected.png
make -C rsx-matrix-draw-reference test-published-ordered13 \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin \
    OUTPUT_RGBA=/new/path/ordered-13.rgba
python3 rsx-matrix-draw-reference/polygon_smooth_research.py \
    /path/to/published-vertices.bin /path/to/primitives.expected.png
```

All external inputs hash checked, not included. Output path must be
new; omit for check only. Exact isolated checksums remain validated
llvmpipe-specific. No arbitrary cross-ICD loosening.
