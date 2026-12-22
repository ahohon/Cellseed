# Original sixth published draw: bounded private TRIANGLE_STRIP

Apply after the 0.47 private original TRIANGLES renderer. The new
explicit callback `render_rsx_triangle_strip` is isolated, not installed
in live GCM by this patch. No guest-memory, GET/REF, flip, presentation
or game frame change.

## Observed actual input and bounded geometry

Scope 5 of the SHA-pinned published guest FIFO is primitive 6,
DRAW_ARRAYS start24/count8, six triangles. All eight original vertices
are consumed, unlike the incomplete suffix of triangle-list scope 4.
Reuse the strict 0.47 VP/FP, constant, array, viewport, surface and
mask validation: 1280x720 A8R8G8B8 and Z24S8, pitches5120, A offset0/Z
0x708000; depth LESS, preserve stencil. Point size 1, line width fixed8,
line smoothing and stipple explicitly disabled. No explicit front/back
polygon mode, polygon smoothing or stipple yet; narrow default fill
reference assumption and existing named depth-clear1/stencil0 defaults.

Only the original eight-point geometry is admitted: integer-near
centers <1/512px, relative offsets to first vertex (0,0), (128,0),
(0,-108), (128,-108), (192,0), (320,0), (192,-108), (320,-108).
Input-strip triangles are (i,i+1,i+2) with the odd triangle's first two
indices swapped. Culling is disabled in this reference profile; use
signed integer edge weights normalized by winding. Each triangle has
absolute doubled-coordinate area 55296. Require strictly positive
weights; reject any covered edge tie or exact halfway color-quantization
before the first private-buffer write. No general tie rule inferred.
Generate all 41472 geometric samples in original assembly order; two
triangles each have 4608 already-covered conflicting samples. Equal
window depth 0 and LESS suppress those (observed overlap ordering),
so 32256 unique pixels write. Source stencil remains preserved.

Independent NumPy oracle inverts the floating coordinate matrix for
each triangle independently from original pinned vertex bytes and
checks full RGBA/BE Z24S8 exactly. It establishes 41472 geometric
samples, 9216 conflicting equal-depth overlaps suppressed, and predicts
that changing only eighth vertex RGB on fresh clear changes 6891 pixels
while depth stays unchanged. Actual private renderer matches those
predictions. Fresh Vulkan independently executes the actual guest VP/FP
and original unmodified attributes, native TRIANGLE_STRIP; full raw RGBA
must match both prior isolated GPU hash and full CPU output. No Vulkan
depth readback, physical PS3, RTX or broad geometry claim.

## Fresh results

Mesa 25.0.7 llvmpipe LLVM 19.1.7, eight subpixel bits, unchanged
pinned original external capture:

- CPU vs Vulkan: 921600/921600 exact RGBA. Independent CPU Z24S8 all
  921600 exact. Unique lit/depth writes 32256, clear 889344.
- GPU RGBA SHA 336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b.
- CPU BE ARGB SHA 1f8c769cf1e3d654b6a431498b21ae9d81bc82ed630325d40bb1a472cc71aa5f.
- CPU BE Z24S8 SHA e7ff5fd90e49c09a20b0baba881ef225d82970c4a3949995914e6d199868d108.
- Changed-color same-depth repeat blocked; fourteen invalid state,
  geometry, count and start mutations preserve targets. Prior list
  callback explicitly rejects the strip input unchanged. The eighth
  vertex's color change on fresh clears produces 6891 changed pixels
  with byte-identical depth, proving this is not list assembly.

## Reproduction

No external binaries or captures bundled. Same original pinned FIFO,
FP and vertex windows and SDK as 0.47. Run:

```sh
make -C rsx-matrix-draw-reference test-published-private-triangle-strip \
    test-published-private-triangles test-published-private-smooth-loop \
    test-published-private-line-strip test-published-private-lines \
    test-published-private-points test-owned-private-points \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin
```
