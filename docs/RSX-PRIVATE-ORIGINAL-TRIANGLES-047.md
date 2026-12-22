# Original fifth published draw: bounded private TRIANGLES

Apply after the 0.46 private original smooth LINE_LOOP renderer. The new
explicit callback `render_rsx_triangle_list` is an isolated bounded
host-reference renderer, not installed by this patch into live GCM.
No GET/REF, guest memory, flip, presentation or game frame change.

## Observed actual input

Scope 4 of the SHA-pinned published guest FIFO is primitive 5,
DRAW_ARRAYS start16/count8. In list topology the first six source
vertices form exactly two complete triangles; the last two are an
incomplete suffix. Read and validate all eight original VP outputs
before any private target write, do not draw suffix vertices. The same
original VP/FP, constant, array, viewport and surface validations apply:
1280x720, A8R8G8B8 and Z24S8 pitches5120, A offset0/Z0x708000; depth
LESS, preserve stencil. Point size 1, line width fixed8, line smoothing
and stipple explicitly disabled. No explicit front/back polygon mode,
polygon smoothing or polygon stipple yet; narrow default fill
reference assumption (plus existing depth-clear1, stencil0 and other
named defaults). Explicit polygon mode is rejected in this profile.

Only the original shape (integer-near centers <1/512px) is admitted.
Relative to vertex0, eight (x,y) offsets are (0,0), (128,0), (0,-108),
(128,-108), (192,0), (320,0), (192,-108), (320,-108). Both triangles
have signed doubled-coordinate area -55296. Draw order is original.
Compute exact integer edge weights at doubled pixel centers; strictly
positive barycentric weights are covered. Any on-edge ambiguity is
rejected before writes (there are no pixel-center ties for this shape).
Interpolate each exact UNORM8 output lane with integer weights over
55296 and nearest integer; reject exact halfway rounding instead of
guessing an implementation-dependent quantization. Validate and
precompute 13824 private samples before modifying either buffer.

Independent Python oracle uses NumPy inverse of floating coordinate
matrix from the original captured vertex bytes (not CPU edge weights)
and reconstructs all RGBA and BE depth. Fresh isolated Vulkan executes
actual original VP/FP, native triangle-list assembly, and all eight
original attributes; full RGBA image must match prior isolated GPU
hash before exact CPU equality. No physical console or RTX equivalence
claimed, no Vulkan depth readback. The measured profile does not
establish general raster tie behavior or support for arbitrary triangle
assembly, clipping or polygon modes.

## Fresh result

Mesa 25.0.7 llvmpipe LLVM 19.1.7 8 subpixel bits, original captured
inputs reconstructed from the unchanged public homebrew external ELF:

- CPU vs Vulkan exact 921600/921600 RGBA, independent CPU Z24S8 exact
  all 921600. Two triangles each 6912 pixels, 13824 lit/depth writes,
  907776 clear.
- GPU RGBA SHA 0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4.
- CPU BE ARGB SHA ed189601686c90ddece45e6fa8ed6841fd0a9635e861f88569b913e229d8ee54.
- CPU BE Z24S8 SHA d1649f05c82593e13b2f031cd0004387f1b5efbc3c594faf88725792776e5080.
- Equal-depth changed-color witness blocked. Fresh isolated clear
  with both incomplete suffix colors inverted yields byte-identical
  color and depth. Twelve invalid geometry, profile and state mutations
  leave both buffers unchanged. All previous reference regressions and
  targeted ASan/UBSan pass; sanitizer output hashes match exactly.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.46. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-triangles \
    test-published-private-smooth-loop test-published-private-line-strip \
    test-published-private-lines test-published-private-points \
    test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
