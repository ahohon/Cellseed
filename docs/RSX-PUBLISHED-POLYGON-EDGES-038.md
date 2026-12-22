# Two isolated guest-published polygon perimeter and stipple scopes

Apply after the 0.30–0.37 standalone references. This uses the same
hash-checked actual published but unconsumed FIFO and actual six-vertex
convex clockwise clip-space polygons, guest ATTR0/3, translated VP/FP,
matrix and viewport. Each scope independently renders to the
reference-cleared 1280×720 RGBA8/D24S8 image. No guest surface writes,
GET advance, GCM integration or display flip. Prior named front-face,
no-cull/depth/scissor/blend reset assumptions apply.

* Scope 12 (primitive 10, vertices 96–101): actual BACK polygon mode
  LINE (0x182c=0x1b01), actual guest line width 1 (0x03b8=8),
  line stipple/smoothing and polygon smoothing off, no polygon stipple.
  Explicit Vulkan indexed LINE_LIST of exactly six perimeter edges,
  including last-to-first; no triangulation or interior diagonals.
  VK_EXT_line_rasterization rectangular mode explicitly requested; this
  host model is not a claim about exact physical PS3 edge coverage.
* Scope 13 (primitive 10, vertices 102–107): actual BACK mode FILL
  (0x182c=0x1b02), explicit polygon stipple enabled (0x147c=1)
  and all 32 words at 0x1480..0x14fc. The worker verifies the exact
  captured row pattern and emits those actual decoded values; the
  independent test extracts the same words directly from the raw
  published FIFO packet at offset 0x498. The original VP/FP operations
  remain unchanged; a separate raster-mask fragment adapter discards
  where the uploaded row bit fails. The fan starts at original vertex
  0 as in scope 9. There is no host approximation of the observed
  fill geometry or replacement of original vertex/fragment color inputs.

For this captured pattern, the separate public expected image supports
the top-origin framebuffer mapping row=(y&31), bit=((x&31)^24),
i.e. reversal of the four byte lanes for the bit lookup. The generated
shader uses actual decoded 32 uint rows and the mask on gl_FragCoord.
This is **a bounded inference for this observed surface and diagonal
pattern**, not proof of arbitrary stipple layouts: row/column permutations
which coincide for this pattern require an additional independent
off-diagonal pattern test. We reject other table words in this probe
rather than claiming general stipple semantics. The plain unswapped
mapping is an explicit negative test. No global shader color tolerance
or unconditional skip of unsupported state.

## Independent public expected image corroboration

Same pinned public primitives expected PNG (720×480 RGBA) as 0.36/0.37.
Its physical-console capture provenance is unverified and its alpha is
opaque; evaluate original geometry at its own pixel centers, compare
RGB, no resample of standalone host output.

* Scope 12: within polygon ROI, all 360 colored pixels within 0.52px
  of the six perimeter segments; color interpolation residual <=2.2
  bytes (measured maximum 2.125020, maximum geometric distance .5).
  This corroborates boundary location and color; it does not assert
  exact one-pixel raster rule at different resolution. No interior
  diagonals observed.
* Scope 13: separately evaluate analytic fan + decoded mask at public
  resolution. Exclude 2px band around triangle boundaries (same
  public-reference comparison approach as previous probes). Correct
  byte-lane mapping 9086/9086 ROI samples exactly agree on clear vs
  colored status; all 9086 within 2 RGB bytes (229 lit, MAE .010888).
  Plain unswapped lookup only 8629/9086 occupancy/color (228 lit,
  MAE 3.613464). This separate reference does not change standalone
  full-resolution oracle tolerances.

## Actual independent standalone Vulkan validation

Perimeter: independent rectangle/line interpolation equations and
pixel-center coverage, reference 0.02px coverage band plus existing
scene-bounded 0.05-byte interpolant margin, constant lanes exact,
strict nearest count separately. For horizontal segments width-one
geometry straddles two rows; every interior x column away from joints
requires exactly one colored sample in the two possible rows. Equal
depth LESS resolves overlapping joints. All exterior pixels exact
clear; an exterior mutation is rejected.

Stipple: independent analytic triangle oracle plus independently
decoded integer mask. All off bits exact clear, same boundaries and
color expectations only at lit cells. No edge-band lit cells in the
measured result, all 782 lit pixels strictly nearest correct.
Negative unswapped mask rejected. The lit-pixel minimum is lowered
only when an explicit sparse coverage mask is passed, while every pixel,
constant lanes and numeric tolerance otherwise retain earlier oracle
rules. No change to unmasked reference tests.

Fresh llvmpipe LLVM 19.1.7, 8 subpixel bits:
* Scope 12: 264/264 strict-nearest certain interiors, 920552 exact
  exterior clear, 784 edge-band checked, 656 colored, all
  921600/921600 validated. Raw SHA
  c2e93314366ff453a87f7668ff11da51607912abe7223f8b1154430a6dd02079.
* Scope 13: 782/782 strict nearest lit, 920818 exact clear,
  zero uncertain edges, all 921600/921600 validated. Raw SHA
  360ca052bc9d5d97a94d138e44d55ecdc5690237cd2aefe14a092c1298e97f21.

Now twelve of fourteen actual guest-published scopes independently
checked under the named assumptions. Smooth line loop and smooth
polygon fill remain unsupported. No complete guest frame, real
surface rendering, display or Windows RTX/physical PS3 comparison.

## Reproduce

Earlier checkpoint contains pinned ELF observer capture, SDK, and
pinned expected image URL/hash. Input hashes enforced. Optional test:

```sh
make -C rsx-matrix-draw-reference test-published-points \
    test-published-triangles test-published-lines test-published-quads \
    test-published-polygons test-published-polygon-edges \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin \
    PRIMITIVES_EXPECTED_PNG=/path/to/primitives.expected.png
```

All external inputs not bundled. CPU ICD must provide explicit
rectangular line feature; do not silently substitute line geometry.
