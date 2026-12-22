# Incomplete ordered host-only replay of twelve actual published scopes

Apply after the 0.30–0.38 standalone patches. This extends only the
optional diagnostic worker, not the emulator's FIFO consumer. Input:
the same immutable original guest-published 0.32 FIFO (PUT 0x1554,
GET 0x1000 at natural stop before successful consumption) and actual
captured ATTR0/3 vertex and FP memory windows. All input hashes checked.
No guest local-memory writes, real RSX framebuffer write, GET advance,
GCM flip or display presentation. Scope 3 (smooth LINE_LOOP) and scope
10 (smooth polygon fill) are intentionally skipped: this is **12/14
incomplete guest-input replay**, not a complete PS3 frame.

Unlike previous isolated images, a single Vulkan device, one logical
RGBA8 color image and one D24S8 depth image persist across all twelve
actual draws in original FIFO order (0,1,2,4,5,6,7,8,9,11,12,13).
Start with reference clear color 0x40404040 and depth 1 only once.
All subsequent render passes load retained color and depth; both are
stored at the end of each pass. Stencil inert and not carried as a
claimed implemented state. Each pass gets the previously validated
scope-specific pipeline, actual guest shader attributes/constants,
stipple/line/quad/polygon adapter and state whitelist. Reference
assumptions remain (depth LESS/write enabled, no blend/cull,
initial reset assumptions, surface and scissor bounded profile).
No execution of the recorded deferred effects; draw snapshots are
selected and validated before the first draw. In particular unsupported
smooth scopes are not replaced with synthetic geometry.

Each submission completes before releasing that pass's draw-owned
resources. Color transitions to TRANSFER_SRC_OPTIMAL for readback
after the pass; it begins the next pass in that same layout before
transition to COLOR_ATTACHMENT_OPTIMAL. Depth remains in
DEPTH_STENCIL_ATTACHMENT_OPTIMAL; external dependency synchronizes
previous attachment writes/transfer reads with subsequent attachment
loads/writes, plus a fence between submissions. See [Khronos render
pass chapter](https://docs.vulkan.org/spec/latest/chapters/renderpass.html).
The shared color and depth images are not recreated between passes.
Each pass's readback is diagnostic only; final output contains only
the original twelve ordered draws.

## Independent exact final-image oracle

First independently rerender the twelve isolated scopes and require
their entire 1280×720 RGBA readbacks match each previous raw SHA-256
obtained with the earlier analytic tests. In these particular scenes
their colored masks are completely disjoint (assert this explicitly).
Thus the independent expected cumulative pixel output is the union of
these validated isolated outputs on an exact clear background. The actual
ordered image is produced by Vulkan on the retained attachments, **not**
by that CPU union. Compare all four channels at all 921600 pixels
exactly; no tolerance. The diagnostic is intentionally constrained
to the recorded disjoint scopes; an overlapping changed capture must
not reuse this oracle without a separate depth/overlap model.

Disjoint masks alone do not prove depth retention. After capturing
the actual ordered output, a separately labeled test-only witness
repeats the actual first POINTS draw with a deliberately changed
magenta fragment output at identical depth. The LESS depth test must
reject it entirely and the readback must stay byte-for-byte identical.
Positive control of that same witness in a *separate* newly cleared
attachment must draw 100 colored pixels. The witness does not form
part of actual ordered result (saved before witness). This is an
actual depth retention probe, not proof of all depth/stencil semantics.

## Fresh result (llvmpipe LLVM 19.1.7)

- 110 real published packets, 14 scope ranges, 86/86 exact guest vertex
  references inspected; 97 deferred effects remain deferred; 27 malformed
  authored captures rejected.
- Twelve isolated source-image hashes matched previous analytical runs.
- Twelve actual Vulkan draws, initial clear once and 11 LOAD color+depth.
- Shared image: **921600/921600 exact RGBA8**, 156425 colored, 765175
  clear; SHA256
  78517e6b788b00a6eab0a07b563680d132146485f4afc78900b07aaae2d0e201.
- Depth witness blocked and positive control 100 colored; result unchanged.
- Smooth scopes 3 and 10 intentionally missing; no GPU consumption in
  emulator, no GET/flip, no Windows RTX or physical PS3 comparison.
  Performance not measured.

## Reproduce

Same exact inputs/tools as 0.38. The prior 0.35 recovery recipe obtains
original public ELF and reproduces all three immutable captures via
read-only observer. SDK/NumPy as documented there. Ordered target
does not require the external expected PNG because prior isolated
raw image checksums are pinned from the independently validated
reference tests.

```sh
make -C rsx-matrix-draw-reference test-published-ordered \
    CAPTURE_FIFO=/path/to/published-fifo.bin \
    CAPTURE_FP=/path/to/published-fp.bin \
    CAPTURE_VERTS=/path/to/published-vertices.bin \
    OUTPUT_RGBA=/new/path/ordered-12.rgba
```

Omit OUTPUT_RGBA for check only; provided path must be new. Exact
isolated hashes are llvmpipe-version-specific. To examine another ICD,
first verify individual analytic tests and establish its own validated
reference hashes instead of silently relaxing this exact ordered test.
External captures, guest ELF and SDK binaries not bundled.
