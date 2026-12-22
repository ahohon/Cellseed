# Two isolated guest-published quad scopes corroborated by public reference

Apply after the standalone matrix bridge, points, triangles and lines
patches. The observer capture is the same exact, guest-published but
unconsumed 0.32 FIFO. No guest surface writes, GET advance, integrated
render, or display flip. Each scope draws independently to the
reference-cleared 1280×720 RGBA8/D24S8 image under the earlier named
reset/scissor/depth/blend assumptions.

* Scope 7, RSX mode 9 QUAD_STRIP: actual eight ATTR0/3 vertices,
  start 40, three four-vertex strips. Vulkan has no native quad strip;
  triangle-list indices expand each vertex group i..i+3 (i=0,2,4)
  as (i,i+1,i+2), (i+1,i+3,i+2).
* Scope 8, RSX mode 8 QUADS: actual eight ATTR0/3 vertices, start 48,
  two independent quads. Expand each i..i+3 (i=0,4)
  as (i,i+1,i+2), (i,i+2,i+3). The actual guest vertices create
  self-crossing perimeters, so choice of diagonal AND submission order
  at equal-depth overlap strongly affects color. No reordering or
  attribute substitution to make conventional rectangles.

Both use original *unmodified* arrays and separate generated uint16
index buffers with vkCmdDrawIndexed. Actual translated guest VP/FP and
runtime matrix stay unchanged. These are native Vulkan triangle
assemblies with candidate quad decomposition validated specifically
against this captured scene, not universal hardware proof. Unknown
state still deferred. For related primitive ordering see
[Khronos OpenGL 1.3 specification](https://registry.khronos.org/OpenGL/specs/gl/glspec13.pdf)
and [Vulkan drawing chapter](https://docs.vulkan.org/spec/latest/chapters/drawing.html).

## Independent public expected-image corroboration

The original pinned public ps3autotests primitives expected PNG is
720×480 RGBA, completely opaque, whereas the captured guest viewport
is 1280×720 and actual guest colors have alpha zero. The public file is
a reference artifact whose capture provenance is not established by this
probe, not a local physical PS3 measurement. Compare only RGB and
evaluate the candidate geometry analytically at the independent
reference's pixel centers; no resampling of the Vulkan results.
The ROI is each scope's bounding box (+2 pixels), excluding a 2px band
at uncertain primitive coverage edges. This intentionally does NOT claim
exact coverage of the differently sized reference or alpha equality.
Every reference ROI sample for the selected split is within 2 bytes
per channel of predicted interpolated color. Alternatives fail
decisively. This separate comparison is not used to loosen the
1280×720 render oracle.

| Scope and split | Within 2 bytes / eligible samples | MAE | Maximum absolute error |
|---|---:|---:|---:|
| 7 chosen b-d | 10338/10338 | 0.284509 | 1.385436 |
| 7 alternative a-c | 742/10288 | 44.422634 | 123.000000 |
| 8 chosen a-c | 11220/11220 | 0.194020 | 1.354190 |
| 8 alternative b-d | 2702/11220 | 35.233094 | 179.000000 |
| 8 chosen reversed triangle order | 9108/11220 | 8.708281 | 119.187498 |

## Full-size standalone Vulkan validation

Reuse the independently computed triangle coverage/interpolant oracle,
no tolerance changes. The quad oracle independently derives quad perimeter
and candidate diagonals; the renderer directly expands indices. Equal
depth and LESS means definite earlier hit wins. All pixels classified
as exact clear, certain interior or narrow edge band; lane-specific
color bounds, constant lanes exact. For these scenes all certain interior
samples also exactly match strict nearest. Negative tests validate
that alternative diagonal topology fails the render oracle.

Fresh llvmpipe LLVM 19.1.7, 8 subpixel bits:
| Scope | Assembled triangles | Strict-nearest interiors | Exact clear exterior | Edge-band checked | Covered pixels | All validated |
|---|---:|---:|---:|---:|---:|---:|
| 7 | 6 | 32232/32232 | 889344 | 24 | 32256 | 921600/921600 |
| 8 | 4 | 20720/20720 | 900856 | 24 | 20736 | 921600/921600 |

Raw RGBA hashes:
- scope 7: 77aa7c6deed50c04a625347808e29324b49369edf0fddc611cbe91c60d8d73d5
- scope 8: 01170365e1cfa26b38584e8906d5342cb3b85afc330b72c04d2a5fc992c4210f

Now eight of fourteen published scopes independently checked, not a
complete frame. Remaining smooth line loop and polygon fill/smooth/
point/line/stipple scopes require separate work. Actual target layout,
guest runtime drawing and flip still unimplemented here. No Windows RTX
or physical PS3 run.

## Reproduce

Fetch reference only for the test (not bundled):

```sh
curl -fLSs 'https://raw.githubusercontent.com/RPCS3/ps3autotests/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/primitives/primitives.expected.png' -o /path/to/primitives.expected.png
sha256sum /path/to/primitives.expected.png
# 95589b70b1030682a1c47f40433d0a0e4cd9d49517e59819e1e576457e5be99d
make -C rsx-matrix-draw-reference test-published-points \
    test-published-triangles test-published-lines test-published-quads \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin \
    PRIMITIVES_EXPECTED_PNG=/path/to/primitives.expected.png
```

See the prior 0.35 reproduction checkpoint for recovering exact captures
through the public original ELF's read-only observer. Every input hash
checked in test; Python NumPy and Pillow, Vulkan header/loader and CPU
ICD, glslangValidator, spirv-val required. No external original artifacts
are distributed with this patch.
