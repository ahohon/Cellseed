# Original published second draw: bounded private stippled LINES

Apply after 0.43 private POINTS. Refactor common validation, actual
VP/FP/constant/attribute evaluation, and BE pixel/depth write in one
private implementation with explicit internal topology. Public old
`render_rsx_points` callback retains its guards. New
`render_rsx_stippled_horizontal_lines` is an explicit **reference-only**
entry, not installed in the GCM main path. It requires the caller's
private disjoint target buffers/source snapshots and has no access to
guest memory or GET/flip. No consumer change, no live original
acceptance, no full framebuffer.

Use the same immutable original guest-published 0.32 FIFO and local FP
and vertex windows reconstructed read-only at natural stop (PUT0x1554,
GET0x1000, no accepted GPU publication). Observer selects scope1
LINES, actual DRAW_ARRAYS start4/count4. The actual original state and
VP/FP/matrix/ATTR0/3 snapshots flow to the same validated interpreter
as POINTS. Surface remains exact observed 1280×720, A8R8G8B8 and
Z24S8 pitches5120, A offset0/Z0x708000, actual source windows outside
both. Existing named reset assumptions including depth clear1,
stencil0 and default full scissor clipped by target. Original preceding
clear f1/0x40404040 applied to private reference buffers only.

## Narrow observed line profile

- Two horizontal directed left-to-right segments, exact snapped length
  128px, four source vertices, start4/count4. Only near-integer centers
  (<1/512px proximity) on observed surface; no diagonal/reversed
  segments or arbitrary widths accepted.
- Guest writes point size back to 1, line stipple enable1 and
  pattern/factor 0x12340003. No explicit width or smoothing write
  yet, scoped default width1 (fixed8) and off smoothing. Require
  exact actual pattern/factor and width1, no smooth/polygon state.
- Measured llvmpipe rectangular Vulkan line reference selects top row
  y=center−1 for integer y; each x column from x0 through x1−1 uses
  stipple bit floor((x−x0)/3) modulo16, least-significant-first,
  independently reset at each line. Only lit columns receive pixels.
- Original guest input colors and exact UNORM8 output channels, no
  substituted endpoints. Independent analytic interpolation at x+.5,
  rational weights denominator256 for length128. Reject exact
  rounding ties instead of guessing host behavior; tested original
  colors no ties in admitted columns. CPU ARGB/depth write uses
  existing LESS semantics, preserving stencil. All state, shape and
  tie checks pass before any private-buffer change.

The pinned public expected PNG at 720×480 corroborates two single
horizontal top-row stippled lines (20 visible samples each there);
pattern phase and subpixel tie may differ with resolution/implementation.
No claim of universal physical PS3 rasterization or RGB/alpha
equivalence to that public image; exact comparison here is to previously
independently validated genuine Vulkan host-input scope1, with the
explicitly measured bounded host raster rule. This is not a broadly
general LINES implementation.

## Fresh exact validation

Actual original scope1 private CPU vs independent actual Vulkan path
exact 921600/921600 RGBA, CPU BE Z24S8 separate independent exact all
pixels, 84 lit/depth writes +921516 clear. Oracle independently
computes per-column lit counts, top-row placement and Python Fraction
interpolants from actual original captured vertex bytes. Actual
Vulkan readback required to match earlier SHA before CPU comparison.
CPU renderer and oracle do not get GPU image as inputs.

- Vulkan logical RGBA SHA
  36cfb2cdb7e65e385488549ea06a68864ef116dd7f37415b3e6e638697609454.
- CPU BE ARGB SHA
  4bd1bbd66f30a458fdf31244e93b8f31280a424153f77d214ce2fbb7e44c7203.
- CPU BE Z24S8 SHA
  11493318f1badb170c2c285f26385786b33e48ce3b5acaee139bab5bffe55b16.
- Changed-color equal depth repeat blocked; six invalid mutations leave
  both buffers unchanged (size/scissor, late non-grid position, wrong
  stipple factor, smoothing, nonhorizontal late position).
- Prior genuine original POINTS exact 921600/921600 plus CPU depth
  unchanged; owned POINTS 256/256 target exact, 36 colored and
  20 unchanged rejects (53 direct checks when dump requested).

Vulkan depth readback not claimed. No guest GPU FIFO consumption,
writeback, GET/flip, RTX or full game frame.

## Reproduce

Same exact external observer captures and local SDK from prior checkpoint
(no binaries or captures bundled):

```sh
make -C rsx-matrix-draw-reference test-published-private-lines \
    test-published-private-points test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```

All input hashes enforced. No default GCM callback change.
