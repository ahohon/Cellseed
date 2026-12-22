# Isolated actual smooth LINE_LOOP, with separate unresolved polygon AA

Apply after the 0.30–0.39 optional references. This adds an isolated
probe for original actual published scope 3, not an integration into
the ordered12 replay or the emulator's FIFO consumer. Exact same
immutable 0.32 guest-published (but unconsumed) capture. No guest
memory/surface writes, GET advance, GCM flip or display presentation.

Scope 3 RSX primitive 3, LINE_LOOP, actual original vertices 12–15.
Actual method state: line stipple disabled, line width=8 fixed units
(1 pixel), LINE_SMOOTH_ENABLE=1. Verify state and preserve original
ATTR0/3, guest VP/FP, matrix and viewport, plus previous named reference
reset/depth/blend assumptions. Vulkan line list of four boundary
segments including the closing edge, actual indexed original vertices;
explicit VK_EXT_line_rasterization RECTANGULAR_SMOOTH and smoothLines
feature required. No fallback to ordinary rectangular lines. The
original loop has crossing diagonal segments; retained draw-order
depth LESS resolves overlaps.

The [Khronos Vulkan smooth-lines section](https://docs.vulkan.org/spec/latest/chapters/primsrast.html#primsrast-lines)
allows implementation-dependent smooth coverage, with an approximate
coverage value multiplying location-zero alpha. The native llvmpipe
smooth-line interpolation initially differs from the naive
unexpanded rectangular pixel-center oracle. Do not paper over this by
loosening color tolerance: in the pinned [Mesa 25.0.7 primary source,
draw_pipe_aaline.c](https://gitlab.freedesktop.org/mesa/mesa/-/raw/mesa-25.0.7/src/gallium/auxiliary/draw/draw_pipe_aaline.c)
(the source retrieved separately had SHA256
594ac049905523b9fd405dac505bc8b7c4493daf4042be276e8f1b7f9c00a275),
width-one AA line setup extends each endpoint by 0.5 pixel and uses
rectangle half-width 1.0, leaving the endpoint colors unchanged.
Thus independent math for that **host-specific model** uses expanded
rectangle coordinates and interpolates along its length (L+1), not
the original L. The coverage-alpha witness uses the product of
lateral and axial saturated falloff distances. No Mesa code is
incorporated or distributed: the mathematical Python oracle was
written independently using that identified behavior. This is not a
claim that real RSX rasterization uses this algorithm.

## Independent public reference corroboration and alpha limitations

At the pinned public expected PNG's own 720×480 pixel centers (no
resize from Vulkan), the actual source geometry independently
predicts all 710 reference colored loop pixels within 0.72px of
the original perimeter segments and 1.1 RGB bytes of their interpolated
colors (measured maximum 0.707111 px and 1.041675 bytes). At intersections
compare candidates belonging only to nearby real segments. Both
horizontal smooth edges demonstrably occupy both adjacent rows.
The public capture provenance is not established by this probe and
its alpha is opaque. It corroborates loop location/color and smooth
coverage presence, **not exact cross-device coverage or alpha**.

All four original captured vertex colors have alpha zero. The actual
Vulkan output must retain exact zero alpha at every colored pixel.
For a separate **test-only opaque-alpha witness**, replace only
original FP alpha with one, keeping RGB unchanged, so smooth-line
coverage becomes directly observable. Compare against the independent
Mesa-specific falloff math. This witness is not the guest FP and
never appears in the actual result image. Exact RGB equivalence of
guest and witness readbacks checked. A deliberately nonzero original
guest alpha fails. No broad byte tolerance: same narrow 0.02px coverage
band, interval floor/ceil of interpolant ±0.05 byte, constant color
lanes exact, strict nearest reported separately.

## Fresh actual llvmpipe LLVM 19.1.7 results

| Scope | Certain interiors exact nearest | Certain exterior exact | Edge-band checked | Covered pixels | All validated |
|---|---:|---:|---:|---:|---:|
| Original guest alpha zero | 1153/1153 | 920408 | 39 | 1174 | 921600/921600 |
| Test-only opaque alpha | 893/1153 | 920408 | 39 | 1174 | 921600/921600 |

Actual guest alpha exactly zero at all 1174 colored pixels; positive
witness 1171/1174 colored pixels have fractional alpha between 0 and
255. Same RGB in both images. Negative nonzero guest alpha rejected.
Raw RGBA hashes:
- actual: f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1
- test-only opaque-alpha witness: 8df65438bcf0e1dc9af4f01ace5dcef352220839839cb9db416c0d700c4f3ab5

The original 0.39 ordered12 diagnostic STILL independent and unchanged:
12 exact isolated hashes reproduced, shared color/depth image exact
921600/921600, original SHA
78517e6b788b00a6eab0a07b563680d132146485f4afc78900b07aaae2d0e201,
depth witness and fresh-depth control pass. No addition of the new
smooth scope to that ordered image in this patch.

## Scope 10 smooth polygon remains a concrete blocker

Actual primitive 10, original vertices 84–89; BACK fill mode and
explicit polygon smoothing enabled. The public expected artifact has
a second hexagon translated 216 pixels horizontally relative to
the scope 9 plain fill at 720×480. Within equal aligned crops the
plain reference has 9344 colored and smooth reference 9404; 60 added,
no lost, 69 shared pixels have altered RGB. Thus a plain fan with no
coverage adaptation is **demonstrably not equivalent**. No exact native
Vulkan polygon-smoothing mode was established; a correct solution must
handle external boundary coverage without internal fan diagonal
artifacts and distinguish RGB from alpha coverage. Do not substitute
an unsmoothed fan or a speculative MSAA resolve and claim success.

Thirteen of fourteen scopes now individually diagnosed under the
specified reference models; ordered twelve remains separate incomplete
host replay, no complete guest frame, real integrated rendering,
display, Windows RTX or physical PS3 comparison.

## Reproduce

Same exact immutable inputs/tools as 0.38, with Mesa 25.0.7/lavapipe and
VK_EXT_line_rasterization smoothLines feature. Prior recipe obtains
pinned ELF/captures and expected PNG separately. Run:

```sh
make -C rsx-matrix-draw-reference test-published-smooth-loop \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin \
    PRIMITIVES_EXPECTED_PNG=/path/to/primitives.expected.png \
    OUTPUT_RGBA=/new/path/actual-smooth-loop.rgba
```

Omit OUTPUT_RGBA for check only; separate target test-published-ordered
(without OUTPUT_RGBA shared with smooth loop test) runs original 12.
No original external guest binary, public expected image, Mesa source
or diagnostic images included in this patch.
