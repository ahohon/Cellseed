# Explicit experimental ideal-smooth polygon route, not PS3 exact

**Default/exact-only remains unchanged. This host diagnostic is
experimental, uncalibrated, and does not establish physical RSX
coverage, depth, timing, game compatibility or an exact frame.**

Apply after live exact-prefix GCM 0.53 and the independent isolated
RSX polygon-point 0.54, polygon-line 0.55, polygon-stipple 0.56 and
experimental rational ideal-smooth 0.57 reference patches. The default
CLI is renderer-null; the bounded owned headless flip stays separate.
The ordinary host-only exact-prefix API can still commit at most ten
verified host-reference draws, and never retries a refused draw with
an experimental model. A renderer pointer in the old exact API cannot
switch this policy; the accidental smooth-pointer negative terminates
at scope9 with no experimental metadata or extra write.

## Explicit host mode and transactional quality

A separate host-only `enable_rsx_experimental_smooth_prefix` accepts
all ten preceding exact callbacks in strict order plus the separately
named experimental smooth callback. Optional following point, line and
stipple callbacks must form a contiguous chain. No CLI/game default,
guest-controlled policy, skipped draw or general mode10 decoder.
A fixed bounded ordinal descriptor table matches the exact original
primitive, start/count, callback and per-draw quality; the five final
polygons all use primitive10 but distinct original ranges and state.
The additional scope callbacks validate full actual guest state and
source data, and the extra GCM guard requires explicitly matching
BACK mode, smooth/stipple state, line width and point size before
invocation. Stipple callback independently validates all 32 rows.
All prior exact and owned range constraints remain unchanged.

`RsxDrawPrefixState` has fixed-capacity committed begin/end/mode and
per-scope quality records, explicit host policy, contiguous verified
host-reference prefix count, uncalibrated draw mask, first uncalibrated
ordinal and BEGIN IO, model identity and conservative surface quality.
The descriptor's tentative quality is local to the transaction. Only
after all source/backing/state validation, actual rendering into
private A/Z, padding checks and guest A/Z, GET/REF and state commit,
append the quality record. A refusal cannot mutate any committed
quality mark. No post-publish allocation. Once the uncalibrated model
really commits, the aggregate surface stays uncalibrated; later
individually verified callbacks do not increase the contiguous
verified-host prefix or clear the taint. This single-surface profile
never reclassifies the existing epoch. Reinstallation/headless flip
and latch attempts fail on the running process, preserving quality.

## Actual live original results

Same unchanged public original ELF, 1280x720 A8R8G8B8 and Z24S8,
pitches5120, actual guest memory, REF remains `0xffffffff` and
PUT `0x1554`. Full color/depth match the independent cumulative
oracle including earlier and exterior pixels. Prior ten actual host
reference foreground pixels are unchanged. Table records naturally
executed scopes, not a reconstruction or skipped FIFO:

| Explicit host profile | Commits | Lit/depth pixels | GET | Next rejection | Quality |
|---|---:|---:|---|---|---|
| Exact-only | 10 | 156155 | 0x13e8 | 0x1408, mode10 SMOOTH | 10 verified, mask0 |
| Experimental smooth only | 11 | 181219 | 0x1420 | 0x1440, mode10 POINT | 10 verified, mask0x400 |
| Experimental + later POINT | 12 | 181225 | 0x1458 | 0x1470, mode10 LINE | same taint |
| Experimental + POINT/LINE | 13 | 181881 | 0x1488 | 0x152c, mode10 STIPPLE | same taint |
| Experimental all scopes | 14 | 182663 | 0x1544 | 0x154c, pseudo FLIP method0xfeac | same taint |

Scope ordinal10 (zero-based) is the original explicit BACK FILL
smooth polygon start84/count6, smooth1/stipple absent. There is no
calibrated exact physical oracle for its alpha/coverage/interpolation.
The separately checked **ideal area-integral mathematical model**
gives 25064 positive-area pixels (24700 full, 364 partial), original
all-zero alpha. The independent Fraction model's full raw RGBA and
BE depth exactly match actual committed guest bytes. Its earlier
720x480 public reference comparison remains **not exact**: ideal9432,
reference9404, 28 extra pixels, no missed, only 3840/9404 exact rounded
RGB. The public capture itself has unverified provenance and opaque
alpha. This mismatch is not fixed or hidden by the experimental mode.

After smooth, actual separate original verified callbacks consume
start90/count6 BACK POINT +6 pixels (explicit smooth0), start96/count6
BACK LINE +656, start102/count6 BACK FILL/stipple1 with actual 32-row
pattern +782. Each isolated foreground is disjoint from earlier
scopes, checked by the independent cumulative oracle, and actual full
A/Z is compared. Their per-draw quality is verified-host-reference,
but the entire surface is still uncalibrated: first uncalibrated
ordinal10 at BEGIN IO `0x1408`, mask `0x400`, verified initial prefix10,
model `ideal_area_integral_smooth_polygon_v1`. Actual full 14 draws
retire 18581 guest instructions with 43 imports; staged stipple-disable
is not committed because next flip pseudo method is unsupported in
this path. No queued headless flip, no headless latch, no physical
present, IRQ, VSYNC, game frame or FPS. Preserve this distinction.

## Proof and limitations

Fresh full normal experimental target: 16 cases, 246551895 exact
byte and metadata checks. Includes exact-only baseline, smooth-only,
all fourteen, shortened later profiles, accidental pointer, wrong
smooth flag/back mode/stipple, wrong starts/counts, actual-render
then reject for smooth and three later callbacks, hole callbacks,
and inability to reinstall or latch. Wrong-state/range controls
refuse before callback; smooth refusal leaves 10 verified scopes and
mask0, later refusal retains all prior tainted bytes and metadata.
Full earlier exact normal target also re-run with new per-prefix
quality assertions. Targeted sanitizer subset documents its six
cases explicitly: exact-only baseline, smooth-only, smooth refusal,
wrong smooth state, all fourteen, later line refusal. Other
experimental negatives normal-only; no false claim of full sanitizer
coverage. Full isolated Release also run.

Every experimental image must be visibly labelled **EXPERIMENTAL /
UNCALIBRATED IDEAL SMOOTH POLYGON MODEL – NOT PS3 EXACT**, actual
partial guest VRAM, not frame. Capture helper reads actual guest bytes
only after independent full comparisons and exact state/quality
verification. Separate machine-readable quality sidecar includes raw
A/Z hashes, model, draw history and actual guest counters. No external
binary, raw captures or independent rendered images bundled.

## Reproduction

Use the SHA-pinned public original ELF, isolated independent Vulkan
reference images and the **independent rational ideal-model** raw
RGBA/depth for scope10 from prior references (none included):

```sh
make test-public-experimental-ideal-smooth-prefix \
 PRIMITIVES_ELF=/path/original.elf LINE_STRIP_RGBA=/path/strip.rgba \
 LINE_LOOP_RGBA=/path/loop.rgba TRIANGLES_RGBA=/path/triangles.rgba \
 TRIANGLE_STRIP_RGBA=/path/triangle-strip.rgba TRIANGLE_FAN_RGBA=/path/triangle-fan.rgba \
 QUAD_STRIP_RGBA=/path/quad-strip.rgba QUADS_RGBA=/path/quads.rgba \
 POLYGON_FILL_RGBA=/path/polygon-fill.rgba IDEAL_SMOOTH_RGBA=/path/ideal.rgba \
 IDEAL_SMOOTH_DEPTH=/path/ideal.depth POLYGON_POINT_RGBA=/path/polygon-point.rgba \
 POLYGON_LINE_RGBA=/path/polygon-line.rgba POLYGON_STIPPLE_RGBA=/path/polygon-stipple.rgba
```
