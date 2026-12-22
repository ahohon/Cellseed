# Original published fourth draw: bounded private smooth LINE_LOOP

New explicit reference renderer `render_rsx_smooth_line_loop` reuses the
strict private source/target ABI and common VP/FP, constant, array,
viewport, surface, depth and mask validation from POINTS, LINES and
LINE_STRIP. This patch changes no GCM callback or default consumer. It
never accesses guest memory, changes GET/REF, or completes a flip.
A separate GCM integration may install this renderer explicitly.

## Observed input and bounded host raster model

Scope 3 of the SHA-pinned published guest FIFO is primitive 3, four
vertices, DRAW_ARRAYS start12/count4, line width=8 fixed units (1px),
line smoothing=1 and line stipple=0. Surface is the same 1280x720
A8R8G8B8 + Z24S8, both pitches5120, A offset0/Z0x708000, known scoped
initial clear depth1/stencil0. All four VP output colors have exact
zero alpha. Nonzero alpha is rejected; no approximate coverage-alpha
behavior is claimed. Only integer-near screen centers (<1/512px) and
the actual directed shape (128,0),(-128,-108),(128,0),(-128,108) qualify.

As independently measured for the Vulkan smooth-line host profile in
0.40, a width-one AA rectangle extends each endpoint by 0.5px axially
and has perpendicular half-width 1px. Derive doubled pixel-center
coordinates X,Y from sample and endpoint. For direction dx,dy, let
L=sqrt(dx²+dy²), dot=Xdx+Ydy and cross=Xdy-Ydx. Coverage for this
validated shape is -L<=dot<2L²+L and cross²<4L² (horizontal axial tie
uses left-inclusive endpoint for positive direction; diagonal has no
tie). Interpolate channel weights with t=(dot/(2L)+.5)/(L+1), reject
halfway-quantization uncertainty. Generate all 1192 admitted samples
before the first write. Depth LESS preserves stencil and resolves the
18 overlaps in original draw order: 1174 distinct pixels. No broad
smoothing support, general coverage alpha, physical PS3 coverage or
RTX comparison is inferred from this bounded measured llvmpipe model.

The independent oracle uses the original hash-pinned captured vertex
bytes and NumPy floating projection and perpendicular distances rather
than this integer cross-product sampling. It compares all CPU RGBA
and BE Z24S8 values exactly; the fresh independently rendered Vulkan
RGBA must also match both the earlier GPU hash and CPU image. It does
not consume CPU sample locations or use the Vulkan image as model input.
No Vulkan depth readback claimed. External original binaries and
captures are never bundled.

## Reproduction

Use the existing pinned external 0.32 observer captures and Mesa Vulkan
SDK from the 0.40 reference. Run the new target and previous controls:

```sh
make -C rsx-matrix-draw-reference test-published-private-smooth-loop \
    test-published-private-line-strip test-published-private-lines \
    test-published-private-points test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```

## Fresh exact result

Fresh reconstructed unchanged external capture, Mesa 25.0.7 llvmpipe
LLVM 19.1.7, 8 subpixel bits:

- CPU vs Vulkan exact 921600/921600 RGBA, independent CPU Z24S8 exact
  921600/921600; 1174 lit/depth writes, 920426 clear.
- GPU RGBA SHA f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1.
- CPU full BE ARGB SHA 90f685fbe5e1824d51cad15dc72dd31507202672ec03ae798369dc38746c1710.
- CPU full BE Z24S8 SHA e0d9930b3ecaea182cf48d263e29c5a7ecab1bca6a4ea9d684a070571a8ce62b.
- Changed-color equal depth repeat blocked; eight invalid mutations
  preserve both buffers (size, scissor, late non-grid position, width,
  smooth disable, late geometry, stipple, nonzero late alpha).
