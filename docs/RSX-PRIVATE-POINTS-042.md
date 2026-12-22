# Bounded private POINTS transaction renderer

This is a renderer component for the separate 0.42 GCM transaction
consumer. Shared interface `include/cellseed/rsx_point_renderer.hpp`
is supplied by the GCM patch; implementation is declared by
`include/cellseed/rsx_points_cpu.hpp`. Install via the opt-in callback
only, no default CLI behavior change. GCM owns batch admission,
source snapshot creation, prior clear application, guest-memory
validation and final atomic commit; this component **never** writes
guest memory or advances GET/REF/flip. It receives const state/source
snapshots and independent private BE spans containing staged color/depth
work images. It validates *every* vertex and descriptor/profile before
any target write. On false no private target bytes change. The caller
must discard private work buffers/staged state on rejection.

This is purposely a narrow owned-fixture renderer, not general RSX:

- Local A-only linear A8R8G8B8 and Z24S8, 1..64 width/height, bounded
  aligned pitches up to 1024; exact span lengths, nonoverlapping
  target ranges and source/target anti-alias guards. Pitch padding
  untouched. Other MRTs must be inactive local placeholders.
- Full color mask, no polygon/line smoothing or stipple, exact full
  viewport transform mapping to window extent, depth LESS, depth
  writes enabled. Explicit scissor entirely in the target. Stencil
  byte preserved; no stencil test semantics. Unimplemented state
  stays disallowed by the companion GCM consumer.
- One contiguous draw range count 1..4, exact position ATTR0 F32x3
  (implicit w=1) and normalized unsigned byte ATTR3×4 descriptors,
  no frequency or alternate arrays. Valid source stride/size and
  local address bounds, fragment code actual bytes exactly matching
  validated identity MOV COL0 in `fp-mov-reference/identity.hex`.
- Actual staged VP instructions and four runtime constant vectors
  decoded through the existing independent VP MOV/DP4 profile and
  linkage checker. Evaluate per guest vertex; reject if POSITION or
  COL0 undefined, unsupported slot/op, nonfinite lanes. Only exactly
  representable UNORM8 output channel values accepted (no arbitrary
  conversion precision assumption).
- Reject unsupported positions (w must be 1, clip z=-1, x/y strictly
  interior; exact half-integer screen centers). Thus window z=0 and
  odd point sizes 1,3,5 have deterministic whole-pixel coverage with
  no boundary tie. Quad bounds intersect scissor. Destination old
  Z24 nonzero passes LESS, writes Z24 zero, preserves stencil byte;
  equal depth blocks subsequent overlapping point pixels. RGBA output
  packed as guest big-endian A,R,G,B bytes without any forced alpha.
- No allocation or throwing operation after the validation phase.
  Unsupported state stops rather than returning synthetic success.

The independent direct fixture uses project-authored shader sources
`vp-mov-reference/matrix.vcg` and `fp-mov-reference/identity.fcg`
with their existing validated compiler-output bytes. Original public
primitives ELF, capture data, and expected PNG not used or bundled for
this owned test.

## Tests

Direct CPU unit executable (strict G++ warnings build separately with
C++20 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror):
three full-pitched-byte independent color+depth expectations including
odd point sizes 1/3/5, overlap, prior depth=0, scissor clipping, shifted
runtime matrix, exact channel order and padding. Twenty unsupported
mutations all reject leaving private bytes untouched (includes bad last
vertex after earlier valid vertices, malformed VP/FP, invalid
descriptor, source alias, unsupported masks, nonfinite and subpixel
precision). 50 checks direct; 53 when optional dump requested.

Separate optional Vulkan comparison: authored synthetic FIFO (same VP
and FP, matrix and four owned vertices) parsed by independent
matrix/draw observer; actual raw untransformed attributes and guest
constant push bytes enter existing translated Vulkan shader pipeline.
16×16 viewport, four three-pixel points (36 colored total), 220 clear
pixels. CPU pitched BE color normalized to RGBA for comparison only;
assert CPU Z24S8/padding exact from independent destination oracle.
Fresh llvmpipe LLVM 19.1.7 GPU readback exact **256/256** target RGBA8,
and **921600/921600** including full 1280×720 host diagnostic exterior.
Vulkan depth readback not claimed; CPU depth and padding and live GCM
commit validated separately.

Companion GCM adapter integration test creates an independently authored
actual guest PPU ELF/FIFO and invokes the renderer only after admission;
agent reported 36 exact colored guest pixels /220 clear, exact guest
Z/padding, actual accepted GET/REF, exit0; 14,807 assertions incl no
callback, malformed/unsupported later packet, shader rejection and
alias rollback. See GCM patch for exact integration target and its
separate live logs. No original public primitives acceptance or game
render claimed. No RTX/Windows or physical console run.

## Reproduce this adapter's owned diagnostics

Apply the matching GCM shared-interface patch plus this patch to the
0.41 version. Optional Vulkan target (same local SDK setup as earlier
reference tests, no original public artifacts needed):

```sh
make -C rsx-matrix-draw-reference test-owned-private-points
```

CPU-only build/run (no SDK required):
```sh
make -C rsx-matrix-draw-reference build/private-points-cpu
rsx-matrix-draw-reference/build/private-points-cpu
```

Main GCM integration target lives in companion GCM patch. No external
binaries are distributed.
