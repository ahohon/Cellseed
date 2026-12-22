# Isolated actual published LINES and LINE_STRIP scopes

Apply after the matrix/draw bridge, first-points and published-triangles
patches. The same immutable guest-published (but unconsumed) 0.32 FIFO
capture, actual ATTR0/3, VP/FP and runtime guest matrix are used. No guest
memory/surface writes, GET advance, GCM integration or display flip.
Each scope draws into its own reference-cleared 1280×720 RGBA8/D24S8
host image. Other deferred state remains unexecuted.

* Scope 1: RSX mode 2, four actual vertices starting at 4, two LINES
  segments. Guest explicitly sets stipple enable and method 0x1db8 =
  0x12340003: pattern 0x1234, factor 3. Width 1 and line smoothing off
  are assumed initial reset values (not explicit writes here).
* Scope 2: RSX mode 4, four actual vertices starting at 8, three
  LINE_STRIP segments. Guest explicitly disables line stipple and
  writes width 0x28 at method 0x03b8, i.e. 5 pixels. The
  [pinned public primitives README](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/primitives/README.md)
  documents the matching source calls and width scaling. Line smoothing
  remains the assumed disabled reset value.

The probe requests Vulkan 1.1 and VK_EXT_line_rasterization with
rectangularLines enabled, stippledRectangularLines for scope 1, wideLines
for scope 2. Device/features rejected if unavailable; no fallback to
different line raster modes. Existing point/triangle scopes retain
their earlier pipeline. The selected rectangular Vulkan mode is the
diagnostic host model, not an asserted hardware PS3 rasterization
equivalence. Prior reset/scissor/depth/blend assumptions apply unchanged.
For scope 1 the width-one segments lie at integer screen y (a boundary
between potential sample rows); scope 2 contains horizontal and diagonal
wide segments which overlap at joints.

The independent analytic oracle uses the [Khronos rasterization
chapter](https://docs.vulkan.org/spec/latest/chapters/primsrast.html#primsrast-lines)
for rectangular geometry, projection along each segment, single-sample
center, interpolants, and stipple pattern progression. It derives
original endpoints and colors directly from captured bytes, not the
worker output. It tests all pixel centers for rectangle membership,
with 0.02px coverage uncertainty band and the same scene-bounded
0.05-byte interpolant margin as the triangle tests (constant lanes
exact, nearest count separately). At overlapping segment joints the
equal-depth LESS test selects the earliest definite hit. All definitely
exterior or stipple-off pixels must match the clear color exactly. For
scope 1, since endpoints lie within .001 pixel of integer coordinates,
the additional per-column oracle requires exactly one covered sample in
the two possible boundary rows for every enabled pattern column, and
none in disabled columns. This rejects missing/duplicate dashes even
though no single row is certain on geometric grounds. A deliberately
removed colored sample fails the oracle. Scope 2 requires >1000 certain
interior pixels of the appropriate interpolant.

## Actual llvmpipe LLVM 19.1.7 results

| Scope | Certain interiors exact nearest | Certain exterior exact | Edge-band checked | Covered pixels | All validated |
|---|---:|---:|---:|---:|---:|
| 1 (stippled) | 0 (all on edge) | 921432 | 168 | 84 | 921600/921600 |
| 2 (wide strip) | 1820/1820 | 919260 | 520 | 2085 | 921600/921600 |

Scope 1 additional exact pattern column count 84/84, and all 84 actual
colored samples are strict nearest. Negative missing sample rejected.
Raw SHA256 logical RGBA:
* scope 1: 36cfb2cdb7e65e385488549ea06a68864ef116dd7f37415b3e6e638697609454
* scope 2: bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401

Point and all three triangle diagnostics also pass unchanged; six of
fourteen original published scopes are now checked separately under
their named reference assumptions. LINE_LOOP uses explicit smoothing
and is intentionally not approximated by a plain line strip. Quads,
polygon modes and stipple, guest target layout/render state, integration
and display all still need validation. No RTX/Windows or console
comparison performed.

## Reproduce

```
make -C rsx-matrix-draw-reference test-published-points \
    test-published-triangles test-published-lines \
    CAPTURE_FIFO=/path/to/gcm-032-published-fifo.bin \
    CAPTURE_FP=/path/to/gcm-032-published-fp.bin \
    CAPTURE_VERTS=/path/to/gcm-032-published-vertices.bin
```

Requirements same as triangle diagnostics plus CPU Vulkan ICD with
the specified line-rasterization extension/features and width 5.
The separate hash-checked capture files are not included in this patch.
