# Original published third draw: bounded private wide LINE_STRIP

Apply after 0.44 private original POINTS and stippled LINES reference.
This adds a third explicit private topology, `render_rsx_wide_line_strip`.
It reuses the common strict VP/FP, constant, array, viewport, surface
and mask validation and private BE pixel/depth write machinery. The
previous public POINTS and LINES callback paths retain their guards.
New LINE_STRIP entry is **reference-only**, not installed in the
live GCM main path. It never writes guest memory, changes GET/REF,
completes flip or claims an original framebuffer.

Exact original hash-checked published capture (0.32 guest PUT0x1554,
GET0x1000, no accepted GPU publication), actual scope2 primitive4
LINE_STRIP, DRAW_ARRAYS start8/count4, four original vertices. Actual
VP/FP and c256..259, ATTR0/3 remain the original snapshots. Surface
1280×720, A8R8G8B8 and Z24S8 pitches5120, A offset0/Z0x708000,
sources outside targets; staged clear f1/0x40404040 applied to separate
private reference work buffers with same named depth1/stencil0 reset
assumptions. Actual line stipple explicitly disabled, actual fixed
width 0x28 (5px); smoothing not yet written, scoped default off;
point size reset1. Depth LESS preserves stencil. All state checks
and sample generation succeed before the first private target write.

## Bounded geometry and independent oracle

Only the exact observed 3-segment shape is admitted, with near-integer
screen centers (<1/512 px) and directions (128,0),(-128,-108),(128,0).
No general line width, diagonal or loop/smooth/stipple support claimed.
Analytic width-5 rectangular line model: doubled pixel-center offsets
X,Y, dot = Xdx+Ydy, cross = Xdy−Ydx, L²=dx²+dy². Admit along-range
0≤dot<2L² and perpendicular rectangle cross²<25L² for diagonal;
for horizontal positive direction use measured llvmpipe top-inclusive
and bottom-exclusive bounds on cross. Interpolate source channels
with exact rational weights dot/(2L²), nearest integer; reject exact
halfway quantization or endpoint ties outside measured profile.
Generate all 2120 admitted samples in original segment order privately
before writing; depth LESS leaves 2085 distinct written pixels (overlap
first-hit wins), no late allocation after validation.

Independent Python oracle uses NumPy floating projection and
perpendicular-distance equations independently from original guest
source bytes and colors, then original segment order, exact nearest
RGBA and full Z24S8. Actual GPU executes independent Vulkan VP/FP
on original untransformed attributes with rectangular line raster
mode; fresh raw hash must match prior isolated-scope hash before
CPU comparison. All pixels exact. No broad tolerance or arbitrary
line geometry accepted. The corner/coverage tie treatment is constrained
to this observed llvmpipe host reference (8 subpixel bits), not
proof of physical RSX device coverage. Vulkan depth readback not
claimed; full CPU BE depth compared to independent projection oracle.

## Results (fresh actual input, llvmpipe LLVM 19.1.7)

- CPU vs Vulkan exact 921600/921600 RGBA, independent CPU Z24S8
  921600/921600; 2085 lit/depth writes, 919515 clear.
- Raw Vulkan RGBA SHA
  bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401.
- CPU full BE ARGB SHA
  5f139e30115bdf2853e32414816272b8bff62aa2f3e508d28f514ae6f3de31c0.
- CPU full BE Z24S8 SHA
  d0a04a2f8d5109e8283b98ba56af09d4ce65b50a0c966b3aa6a0224a5a041c1a.
- Repeat same actual scope at equal depth with changed source color
  blocked completely. Seven invalid profile mutations (size, scissor,
  late non-grid position, width, smooth, late geometry, stipple)
  leave both private targets unchanged.
- Previous original POINTS and stippled LINES exact all pixels,
  plus prior owned POINTS exact 256/256 and padding/depth oracles;
  20 unchanged rejects, 53 checks when output requested.

This is a third isolated original private renderer scope, not a
successful live original GPU publication/flip or game frame. No RTX
or physical-console/Windows comparison.

## Reproduce

Same prior 0.35 pinned external ELF observer recovery and SDK setup;
capture hashes verified. No external binaries/captures bundled.

```sh
make -C rsx-matrix-draw-reference test-published-private-line-strip \
    test-published-private-lines test-published-private-points \
    test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
