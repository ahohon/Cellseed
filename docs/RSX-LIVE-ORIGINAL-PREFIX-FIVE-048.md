# Original fifth actual public guest draw prefix

Apply after the separately checked live four-prefix GCM 0.47 and
private TRIANGLES 0.47 renderer. Host-only
`enable_rsx_draw_prefix(points, lines, strip, loop, triangles)` adds
an optional fifth independently validated draw. Omitted latter
callbacks preserve exact previous behavior. Passing a TRIANGLES
callback without the preceding smooth-loop callback is rejected
before bridge installation. The default CLI is still renderer-null;
owned headless flip remains a separate bounded profile.

The unchanged original public `primitives.ppu.elf` runs from genuine
entry to guest PUT `0x1554`. The opt-in consumer admits the exact
mode order 1, 2, 4, 3, 5 and validated original 1280x720 A8R8G8B8 /
Z24S8 surface. First four scopes retain the existing four-vertex cap.
Only after all four complete may the fifth mode5 TRIANGLES stage a
strictly matched DRAW_ARRAYS start16/count8. This does not widen any
old owned or earlier original profile. Existing per-attribute bounded
private staging validates actual memory spans, no source/target
aliasing, complete source bytes and private callback constraints. All
eight original vertices are read and validated; complete two
triangles use the first six, and the incomplete two-vertex suffix is
not drawn as established by the isolated exact Vulkan reference.
Each successful complete BEGIN / DRAW_ARRAYS / END scope stages
state and attachment bytes, validates, draws privately, then commits
A/Z and advances guest GET. No partial fifth writes or arbitrary
geometry admitted.

Fresh original guest result: 18,576 instructions, 43 imports;
committed GET endpoints `0x1238`, `0x1278`, `0x12b0`, `0x12e8`,
`0x1318`; 100 / 184 / 2269 / 3443 / 17267 cumulative lit pixels.
The fifth adds 13824. REF remains `0xffffffff`; next natural
unsupported mode6 TRIANGLE_STRIP BEGIN at IO `0x1328`. No flip.
Independent analytic POINTS/LINES plus the SHA-pinned raw Vulkan
isolated strip, loop and triangles images are merged in guest order;
foregrounds are proven disjoint. All guest color and depth words
match for each observable prefix and natural stop, with 74,057,519
exact checks over the full control suite.

A fifth callback which executes the real private TRIANGLES renderer,
then deliberately changes private color and returns false preserves
all previously committed 3443 pixels, full depth, GET `0x12e8`,
line smoothing still enabled, and old primitive state. Separate
observer-only controls replace exactly one already-written fifth
DRAW_ARRAYS data word **after guest construction and before its
original PUT**: wrong count9, count7 and start17 each reject at
IO `0x1308` before callback, retaining identical prior buffers and
state. The positive original and all earlier controls do not modify
that data or the external ELF. Earlier two/three/four-prefix and
first/second/third/fourth refusal paths still pass. No outside code,
commercial game, raw captured image or binary bundled. No actual
headless latch, physical-console equivalence, RTX or FPS inferred.

Reproduce using the SHA-pinned public original ELF and raw Vulkan
isolated images separately recoverable from the prior reference
targets (not included):

```sh
make test-public-draw-prefix-five PRIMITIVES_ELF=/path/to/primitives.ppu.elf \
    LINE_STRIP_RGBA=/path/to/strip.rgba LINE_LOOP_RGBA=/path/to/loop.rgba \
    TRIANGLES_RGBA=/path/to/triangles.rgba
```
