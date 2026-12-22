# Three isolated triangle scopes from the actual published primitives FIFO

Apply after the matrix/draw bridge and first-points patches. This extends
the existing optional standalone CPU-Vulkan probe to three additional
captured draw scopes (zero-based indices 4, 5, 6), without changing the
GCM runtime or the observer. The exact immutable capture is the same
source documented in RSX-MATRIX-DRAW-BRIDGE-030.md and
RSX-FIRST-POINTS-032.md. It was guest-published (PUT 0x1554, GET 0x1000),
but not consumed by the emulator. No reset, framebuffer update, flip,
or GET advance is performed here.

| Scope | RSX mode | Original start/count | Vulkan input assembly |
|---|---|---|---|
| 4 | 5 | 16 / 8 | TRIANGLE_LIST |
| 5 | 6 | 24 / 8 | TRIANGLE_STRIP |
| 6 | 7 | 32 / 8 | TRIANGLE_FAN |

The probe submits the original eight vertices per scope, using their
captured ATTR0 and ATTR3, actual translated DP4/MOV VP and identity MOV
FP, unchanged guest matrix and viewport, and checks the constrained state
profile. In particular line stipple and smoothing are disabled and the
later explicit polygon mode/smoothing/stipple writes have not yet
occurred at these scopes. Each probe begins on a separate cleared host
image. Reference reset assumptions: fill mode, depth clear 1, depth
write enabled, smooth color interpolation, no culling or blending,
full scissor, one sample. These are assumptions, not all guest-programmed
values. The actual depth function LESS and guest color clear 0x40404040
are retained. The other deferred surface effects remain unimplemented
and are never executed by this probe. It does not compose independent
scope images into a claimed guest framebuffer.

The analytic Python/NumPy oracle decodes the original big-endian
positions/colors independently; all these vertices have z=-1 and
computed w=1. It builds each triangle from the Vulkan assembly
rules ([Khronos drawing chapter](https://docs.vulkan.org/spec/latest/chapters/drawing.html)):
list ignores its incomplete final pair; strip alternating winding is
immaterial when culling is disabled; fan uses its first vertex as the
common anchor. Zero-area triangles have no filled fragments. For each
pixel center it uses barycentric interpolation, and the known equal
depths under LESS mean an earlier definite hit blocks later hits. Near
coverage boundaries (0.02 screen pixel band) a valid earlier/next triangle
or clear may be considered depending on coverage. All certain exterior
pixels must be exact clear, constant lanes exact, and color expectations
are computed per triangle. For nonconstant lanes the bounded numeric
test uses only floor/ceil of the computed interpolant interval of
±0.05 byte; the strict nearest count is reported separately. This
is a narrow reference tolerance for these measured scenes, not an
emulator-wide color policy or a Vulkan precision guarantee. The probe
requires at least eight subpixel precision bits and the observed Vulkan
CPU ICD (8 bits). See also the [Khronos rasterization
chapter](https://docs.vulkan.org/spec/latest/chapters/primsrast.html).
Every pixel is checked and a mutated exterior pixel is rejected.

## Reproduction

```
make -C rsx-matrix-draw-reference test-published-points test-published-triangles \
    CAPTURE_FIFO=/path/to/gcm-032-published-fifo.bin \
    CAPTURE_FP=/path/to/gcm-032-published-fp.bin \
    CAPTURE_VERTS=/path/to/gcm-032-published-vertices.bin
```

As for the POINTS probe, Vulkan header/loader, CPU ICD, glslangValidator,
spirv-val required; triangle oracle also requires Python NumPy. Use
CPPFLAGS, VULKAN_LIBS, GLSLANG, SPIRV_VAL for a local SDK. No original
capture/guest ELF bundled. Hash checks precede GPU use.

## llvmpipe LLVM 19.1.7 results (1280×720 each)

| Scope | Certain interiors exact nearest | Certain exterior exact | Edges validated | All pixels validated | Colored pixels |
|---|---:|---:|---:|---:|---:|
| 4 | 13816/13816 | 907768 | 16 | 921600/921600 | 13824 |
| 5 | 32232/32232 | 889344 | 24 | 921600/921600 | 32256 |
| 6 | 28732/28732 | 892834 | 34 | 921600/921600 | 28760 |

Raw logical RGBA8 SHA256:
* scope 4: 0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4
* scope 5: 336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b
* scope 6: 99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34

The previously validated first POINTS result stays unchanged: 64 certain
interior pixels exact source colors, 921456 certain exterior exact clear,
80 edge-band pixels checked, 100 colored pixels. Together, four of
fourteen captured scopes have an independently checked isolated draw.
Unimplemented lines/stipple, loop, quads/quad strip, polygon raster
modes/stipple, guest surface writes and display presentation remain.
No Windows/RTX or physical PS3 comparison is claimed.
