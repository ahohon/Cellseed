# Standalone first POINTS draw from the published primitives FIFO

This is the next explicit verification after the read-only
[shader/vertex bridge](RSX-MATRIX-DRAW-BRIDGE-030.md). The source is the
**actual first guest-published POINTS scope** from the 0.32 GCM observer
capture (1364 bytes/110 packets, PUT=0x1554, GET=0x1000; consumer rejected the
first color-mask method, so the captured original transaction remains
unconsumed in the emulator). No GCM integration, real target-memory write,
GET advance or display flip is performed by this independent diagnostic.

The standalone optional test requires the exact separately retained capture
files (SHA-256 recorded in the bridge document). It extracts the first
POINTS scope of 4 original vertex references from the captured local guest
memory windows, using the guest F32x3 and UBx4 array descriptors, actual VP/FP
microcode and c[256..259] matrix bytes. The actual generated GLSL uses the
validated VP DP4/MOV decoder and the existing actual FP MOV decoder. A
small interface adapter replaces only the earlier synthetic two-float
vertex input layout with full source input vec4 at locations ATTR0/3 and
runtime 4×float4 guest constants. **The Vulkan shader receives the actual
untransformed source attributes**, not the CPU-transformed positions.

The probe requires the observed point size 5, actual viewport/surface extent
1280×720, color masks, depth function/enable, color clear, Z24S8 format,
viewport transform and clear token. Point size is passed to the vertex
shader. Actual viewport scale `(640,-360,0.5)` and translate `(640,360,0.5)`
map clip coordinates to the host Vulkan positive-height viewport: the
adapter flips y and maps z through `(z+w)/2`. Uses one `POINT_LIST` draw,
RGBA8 logical color attachment and D24S8 depth attachment. It explicitly
chooses depth clear=1 and depth write enabled as reference reset
assumptions (not values written in the captured guest FIFO; the open
[RPCS3 register-reset implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/rsx_methods.cpp)
is corroboration of those candidate defaults, not a physical PS3 measurement).
The background is the actual guest `0x40404040` color clear (each channel 64).
It uses a standalone host image, not the guest ARGB8 local-memory layout,
with other unimplemented state outside the bounded point probe. It does not
simulate the remaining 13 scopes or actual display behavior.

## Independent coverage oracle and measured results

On software Vulkan llvmpipe LLVM 19.1.7, the four point centers derived
independently from the actual captured vertices are (64,666), (192,666),
(64,558), (192,558) (rounded screen coordinates). Their logical RGBA8
colors are `00ff0000`, `0000ff00`, `ff000000`, `00000000` respectively.
The [Khronos Vulkan point rasterization specification](https://docs.vulkan.org/spec/latest/chapters/primsrast.html#primsrast-points)
describes point squares centered on the rasterized vertex. The independent
reference uses each pixel center, expected source color and the point
extent: all pixels certainly inside must be the exact source color, all
pixels outside the small boundary band must be exactly clear, and edge
samples may only be the point color or the clear color. No general byte
color tolerance is used. Because these centers happen to be very near
integer coordinates, attachment coverage right on the point edge is
classified separately rather than claimed as universally exact.

- 4 actual source vertices; one host POINT_LIST draw, no substitute triangle.
- 25 actual colored pixels per point (100 total).
- 16 certainly-internal exact color pixels per point, 64 total.
- 921456 exterior exact clear pixels; all 80 edge-band pixels validated as
  either the expected point color or clear; 36 colored edge pixels observed.
- Raw 1280×720 RGBA readback SHA-256 on this software Vulkan implementation:
  `375f4f92efbba622df8d1370489ce4cc16674a979cafed6e9ff13923bef3e1e7`.

The artifact is a verified **standalone actual input draw**, not a complete
primitives framebuffer, not the actual integrated PS3 frame, and not an
indication God of War III is running. It establishes one primitive/viewport
projection path under the named assumptions. Windows RTX and console
comparison still not performed. Capture data and shader contents from the
external ELF are not included in this source patch; the input snapshot must
be obtained from the separate observer of the public external test. RGB
visual inspection should ignore alpha (points happen to have alpha 0);
the readback/oracle still validate all four channels.

## Reproduction

```
make -C rsx-matrix-draw-reference test-published-points \
    CAPTURE_FIFO=/path/to/gcm-032-published-fifo.bin \
    CAPTURE_FP=/path/to/gcm-032-published-fp.bin \
    CAPTURE_VERTS=/path/to/gcm-032-published-vertices.bin \
    OUTPUT_RGBA=/new/path/point-scope.rgba
```

Requires Vulkan loader/header, glslangValidator, spirv-val and a CPU Vulkan
ICD with largePoints and D24S8 support. `CPPFLAGS`, `VULKAN_LIBS`, `GLSLANG`
and `SPIRV_VAL` may specify a local SDK. Omit `OUTPUT_RGBA` for validation
without a retained image. Input hashes are enforced before invoking the
shader compiler or Vulkan. The original FIFO consumer must continue to
stop/defer semantics that this probe has not established.
