# Read-only RSX matrix/color draw-state bridge (0.30)

## Independent evidence from the original primitives workload

Guest code in the pinned open
[ps3autotests primitives test](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/primitives)
(SHA-256 of ELF `ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b`)
writes the five VP instructions described in [RSX-PRIMITIVES-DP4](RSX-PRIMITIVES-DP4.md).
The original `.cellGcmSetVertexDataArray` calls at `0x12684` and `0x126e4`
set frequency=0, stride=16, size/type (3,2) and (4,4), location=0,
respectively. This is confirmed by the captured guest method payloads.
The 0.30 read-only observer reached the unsubmitted FIFO, and the 0.32 GCM
observer reached the actual natural `STW` at PC `0x13dc0` issuing the first
published PUT=0x1554. Consumer rejected the initial unsupported packet
`0x00040324` (value `0x01010101`); GET stayed 0x1000. No queued graphics
commands are claimed executed, and the flip is pending.

Actual published FIFO (1364 bytes, 110 packets) contains:

| Method(s) | Observed value(s) / interpretation |
| --- | --- |
| `0x1e9c`, `0x0b80` | slot-zero upload/start, five (80 bytes) VP instructions |
| `0x1ff0`, `0x1ef8` | ATTR0/3 mask 9; transform timeout `0x20ffff` |
| `0x1efc` | 17-word packet, start c256 (4 matrix rows) |
| `0x1740`, `0x1680` | F32x3 position, frequency0 stride16, local offset `0xa8c400` |
| `0x174c`, `0x168c` | normalized UBx4 color, frequency0 stride16, local offset `0xa8c40c` |
| `0x08e4`, `0x1ff4`, `0x1d60` | local FP address `0xa8c001`, result mask `0x25`, FP control `0x02000440` |
| `0x1714`, `0x1808`, `0x1814` | zero cache invalidate, BEGIN/END, vertex batch ranges |
| final `0x0004feac` | pending guest flip token for display buffer 0 |

0.30 unsubmitted snapshot contained the same draw commands without the final
flip. The method vocabulary and packing are independently corroborated by the
pinned open PSL1GHT
[vertex-array binding and draw-array writer](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/librsx/commands_impl.h#L1173-L1247),
[program upload, constant and FP binding](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/librsx/commands_impl.h#L605-L749),
[NV40 method constants](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/include/rsx/nv40.h),
[attribute slots and types](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/ppu/include/rsx/gcm_sys.h#L465-L487).
The independently published [RPCS3 vertex fetch implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/Program/GLSLSnippets/RSXProg/RSXVertexFetch.glsl#L75-L141)
corroborates direct memory-order single-byte channels normalized by 255,
BE 32-bit positions and the implicit W=1 for a three-component attribute;
this is evidence, not copied implementation or physical-console proof.

## Bridge boundary

`matrix_draw_ref::inspect` is a read-only bounded capture analyzer. Its
inputs are a contiguous big-endian FIFO snapshot and nonoverlapping local
memory windows with independent guest local offsets; no host memory is
resolved from guest data. It requires valid complete packet sizes,
slot-zero program upload, direct matrix state, known attribute format and
location, valid shader input/result masks, complete validated FP identity
COL0 MOV, complete primitive scope and range/budget checks. All vertex data
is fetched directly from the actual descriptor address/stride/index. It
then evaluates the existing DP4 shader profile with the **actual raw guest
constant words** and the source position/color. It preserves primitive type,
original ranges, source bits, exact clip position, identity FP color, shader
code/constant descriptor and ordered raw deferred state for each scope.

Recognized viewport, surface/DMA, render-target/window, color mask, depth,
clear, point/line/smooth/stipple and polygon method writes are collected
as **deferred effects only**. These include the initial color-mask packet
that still stops the real device consumer. None are treated as rendered
or executed. Unknown/unbounded/unsupported packets stop inspection with an
exact method/offset and no partial result. Non-increasing packets are only
accepted in their bounded supported roles; the analyzer does not follow
arbitrary jumps or calls. `0x0004feac` is separately recorded only as a final
pending flip token. No status, GET/PUT, render target, frame or display
buffer is modified. `complete_render=0` is unconditional in this analyzer.
Its `--published` / `--unpublished` flags identify caller provenance; only
the exact SHA-pinned observer tests establish the original capture status.

The 14 draw scopes and 86 vertex references match the independently
published README: points/lines/strips/loops, triangles/fans/quads and
polygons. Triangle scope retains 8 requested references, even if a future
assembler discards trailing unmatched vertices. This analyzer must not
substitute a triangle for a different primitive, infer unsupported render
state, convert clip space to screen pixels, complete the flip or advance GET.
The first scope contains actual points 0..3, point size 5 and deferred
viewport/depth/surface state. All captured transformed z=-1 and w=1 in guest
clip coordinates; a real renderer still needs the proper RSX depth transform,
point size/raster rules, target memory and clear/depth semantics.

## Regression and actual result

The authored stream tests nontrivial independent offsets/strides, two draw
scopes, changing constants and vertex memory, normalized color fetch and
27 malformed/unknown/range/flip cases rejected without partial output.
The original *unpublished* immutable captures and *published but unconsumed*
stream both pass independent range and raw-bit oracles. In the 0.32 stream,
**110 packets, 14 draw scopes, 86/86 actual guest vertex source/clip/COL0
references** are checked; **97 deferred render-state effects** and pending
flip buffer 0 remain. This is actual guest shader state and transformed
vertices, **not an original framebuffer or Vulkan frame**.

The raw capture files are externally obtained from read-only Cellseed
observers of the open public ELF; none are included in source packages.
SHA-256:

| Capture | Size | SHA-256 |
| --- | ---: | --- |
| Unpublished FIFO | 1356 | `1454a5ce1266a86d9db3b9ccf968082fb9307a6e6500f107c18f126bb4815f77` |
| Published rejected FIFO | 1364 | `f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775` |
| FP local `0xa8c000` (same both) | 16 | `332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31` |
| Vertex local `0xa8c400` (same both) | 1728 | `6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9` |

Reproduce CPU-only tests:

```
make -C rsx-matrix-draw-reference test
make -C rsx-matrix-draw-reference test-capture \
    CAPTURE_FIFO=/path/to/unpublished-fifo.bin \
    CAPTURE_FP=/path/to/fp.bin CAPTURE_VERTS=/path/to/vertices.bin
make -C rsx-matrix-draw-reference test-published \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin CAPTURE_VERTS=/path/to/published-vertices.bin
```

This component is deliberately separate from the real FIFO transaction:
first implement/validate the deferred surface + viewport/depth/clear and
point primitive path, then connect a verified producer/consumer pipeline.
It does not grant authorization to consume or acknowledge the currently
rejected transaction. No physical PS3, RTX, God of War III or FPS claim.
