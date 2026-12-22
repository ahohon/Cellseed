# EXPERIMENTAL, uncalibrated ideal smooth polygon (scope 10)

**Not an exact RSX implementation, no live dispatch/install, no game
frame claim.** The 0.53 research blocker remains. This patch adds an
explicitly separate, opt-in mathematical-model callback and standalone
proof target to the independent reference directory. The precise
BACK FILL, POINT, LINE and STIPPLE callbacks continue refusing actual
scope10. Existing CLI and GCM paths are unchanged. The new target is
not a dependency of normal `test` or any exact reference target.

## Model choice, primary sources, limits

The pinned [public primitives test README](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/primitives/README.md)
and actual published guest FIFO establish scope10 primitive10,
start84/count6, BACK FILL, polygon smoothing enabled, polygon stipple
absent; line smooth/stipple disabled and width8. No primary hardware
coverage algorithm established. [Khronos GL 2.1 §3.5.3](https://registry.khronos.org/OpenGL/specs/gl/glspec21.pdf#page=125)
describes polygon AA via pixel-square intersection and area-integrated
fragment data, and [§3.12](https://registry.khronos.org/OpenGL/specs/gl/glspec21.pdf#page=214)
applies the coverage multiplier to alpha. Importantly, GL §3.2 permits
alternative coverage computation subject to local/monotonic conditions;
this is not evidence that the physical RSX uses the ideal area model.
[Vulkan rasterization](https://docs.vulkan.org/spec/latest/chapters/primsrast.html#primsrast-polygonmode)
does not supply a native GL-style polygon-smoothing mode. 0.53 measured
both Mesa llvmpipe/softpipe GL_POLYGON_SMOOTH enable as a no-op on this
scene; GPU readback of that nonsmooth host path is not a valid smooth
reference.

`render_rsx_polygon_smooth_experimental` chooses an **ideal GL-inspired
model**, not an approximation presented as exact console behavior:

- Use actual hash-pinned original scope10 source vertices and validated
  declared identity VP/FP, constant, arrays, 1280x720 A8R8G8B8 and Z24S8
  private surfaces as existing references. Require exact named original
  state, BACK FILL with smooth=1 explicitly, stipple absent, tightly near
  tenth-grid coordinates (<1/65536px), same exact six-point strict convex
  hexagon shape. No arbitrary geometry, clipping, alpha-test, blend,
  facing or multisample policy inferred.
- Triangulate convex hexagon around original vertex0, independently
  clip each triangle against the pixel square, measure area and
  centroid, integrate affine source lanes across the clipped triangle.
  Sum all triangle-piece contributions in the pixel before one depth/color
  operation. Internal fan edges are not separate AA primitives, so no
  internal seam from overlapping coverage or repeated depth tests.
- Ideal positive area, no fitted coverage cutoff. RGB = sum(area*mean
  RGB)/sum(area). Alpha = sum(area*mean alpha) / full pixel area (i.e.
  area-mean alpha times coverage). Named experimental nearest half-up
  UNORM8 conversion with tiny numerical tie stabilization. Original
  source alpha is zero; test-only opaque input makes coverage observable.
- One constant window z=0 with LESS per positive-area pixel (all
  original clip z=-1,w=1), preserve stencil. No alpha test or blend in
  this explicit reference model; even covered samples quantizing alpha0
  still color/depth write. No claim that physical RSX does this.
- Validate state, convex shape, bounded clip, all integrals and sample
  list before any write to caller's independent private buffers. Wrong
  state, geometry/count/start, missing smooth flag or unsupported inputs
  refuse unchanged. This callback is never silently selected on an exact
  renderer refusal.

## Independent mathematical proof, not GPU/console proof

C++ integrates polygon centroid moments in local tenth-pixel coordinates
using long-double arithmetic. Independent Python Fraction oracle clips
using exact rational coordinates, then triangulates each clipped piece
and integrates affine values over those subtriangles (full-square
interior uses exact center mean). It uses original pinned vertex bytes,
not C++ sample positions/coverage or a GPU/public image as model input.
The two implementations agree on every RGBA/depth pixel for the real
zero-alpha input and separately for the test-only opaque witness.

At actual guest dimensions 1280x720:

- 25064 positive-area writes, 24700 full squares, 364 partial squares;
  896536 unchanged exterior. Exact C++ vs independent rational model
  921600/921600 RGBA and depth for *both* inputs. No exact-half quantizing
  ties for these inputs at this size.
- Original zero-alpha model RGBA SHA
  57563a6addd0ac937e903b6af6cd3f4ff2bd150d7f6fdf5b4fd9d630035d72e6,
  BE ARGB SHA a827972f98cadefd1b550c1830b53f1fa429b86cb6dfcaf7a78c019acaf1556d.
- Opaque test-only model RGBA SHA
  9c12d3860ded41448125ba59d5a3a62c5135a6f604a9b8794b5da70df2d7e871,
  BE ARGB SHA bdbaa1da28b4f5a383bbc40e9412124743c73e8b1aaf1c065a43cd38c8ef6d12.
  RGB and depth byte-identical to original input; 344 fractional alpha
  bytes (1–254), 8 positive-area alpha bytes quantize to 0; remaining
  12 partial squares quantize alpha to255. Original input all 25064 lit
  alpha bytes remain exactly zero.
- BE Z24S8 SHA (both inputs)
  2cff5f745892e4ccae2e2fafc04811ae22c5c22a7fee5ff6ff0d4763d02b6d80.
- Equal-depth changed-color repeat blocked completely. Fresh arbitrary
  sentinel control matches all covered colors and preserves stencil
  0x5a, while all exterior color/depth pairs stay unchanged. Fifteen
  negative geometry/state/start/count mutations reject atomically for
  each witness; existing exact polygon callbacks reject this actual
  smooth scope unchanged.

## Explicit relative mismatch / uncalibrated status

Prior fresh GL same-scope nonsmooth output at 1280x720 has 24880 lit
(184 fewer than ideal model); it is not a smooth oracle. Compare
separately at the pinned public expected PNG's own 720x480 resolution,
not a resized 1280x720 image. Its whole ROI contains 9404 lit pixels,
ideal model 9432, 28 extra and zero missed; only 3840/9404 exact rounded
RGB (40.83%). The model has 200 partial squares, 9232 full squares and
83 exact-half ties at those dimensions. PNG alpha is opaque everywhere,
whereas actual source alpha is zero. No physical raw depth, coverage,
actual device sample precision or capture provenance established.
The relative extra occupancy is 28/9404 = 0.30%, but this does not
establish exact RGB/alpha/depth or physical RSX behavior. The separately
proved 0.53 area cutoff hypotheses are deliberately not fitted into
this model. Experimental results must remain labelled **UNCALIBRATED**.

## Reproduction

No external binaries, PNG, FIFO captures or output images bundled.
Same original source pins and captured FIFO/FP/vertices as prior
references; pinned public PNG separately supplied. Explicit target:

```sh
make -C rsx-matrix-draw-reference test-experimental-smooth-polygon \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin \
    PRIMITIVES_EXPECTED_PNG=/path/to/primitives.expected.png
```

This test is a model verification, not a physical GPU/PS3 test. The
actual exact-reference route must still stop at scope10. No live
integration included in this patch.
