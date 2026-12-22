# Explicit owned-guest POINTS transaction interface (delta 0.42)

Opt-in `--lv2-cell-page-gcm-point-bridge` builds on 0.41. Default CLI **has
no renderer callback installed** and continues to reject BEGIN_END. No
automatic rendering of external public ELF, full frame, host present,
flip, IRQ or fabricated GPU success. A separate audited CPU adapter may
be explicitly installed by a trusted owned-fixture host harness using
enable_rsx_point_bridge(renderer). This delta contains no renderer
implementation. Previous profiles unchanged.

Public ABI: [PSL1GHT DrawVertexArray](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/librsx/commands_impl.h)
writes BEGIN_END, vertex batch (count-minus-one high8, start low24) and
END. [PSL1GHT NV40 register header](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/nv40.h)
names POINTS=1 and vertex batch method; previous stage docs specify
surface/FP/VP/attribute/clear/primitive register ABIs.

This bounded grammar permits one exact POINTS BEGIN=1, one DRAW_ARRAYS
count1..4 within the 24-bit index range and END=0, no other method inside the scope. After END only
zero NOP or exact SET_REF are allowed. A second draw, flip, unsupported
method, malformed/unfinished scope rejects before any callback. No
renderer installed means explicit rejection at BEGIN. Surface size 1..64
each, exact validated prior linear A/Z surfaces. Require explicit validated
transform, fragment binding, mask9/full color mask, ATTR0 F32×3 and ATTR3
packed U8×4. Validate first/count against actual bounded guest backing,
copy strided input byte spans and first 16 FP bytes privately; reject
source/target overlap. No other attributes or arbitrary memory pointers
exposed. State is frozen after END. A/Z spans are private pitched BE
bytes of exact validated surface span, max1 MiB each. Apply all previously
planned clears **privately** in stream order, requiring their ranges to
belong to same target (no generalized alias overlay). Only if complete
batch passes, invoke typed callback `RsxPointRenderer`. False means
discard private output and all staged state/GET/REF. True means actual
renderer accepted; verify unchanged padding and write only active rows
to guest local VRAM then commit registers/GET/REF. No allocation or
failing validation after memory writes begin. Callback contract: no
live guest memory, no retained spans, external side effects or exceptions.

Tests:
* make test-point-bridge generates an **owned** compact guest using
  already authored project synthetic matrix/identity FP fixture words,
  explicit own four vertices, exact 16×16 BLV2 GCM state and local
  VRAM setup. Guest executes actual copy loops into mapped FIFO & local
  shader/vertex memory and genuine PUT store; no external capture
  or host rewriting. CLI no-renderer rejection. Explicit test-only
  refusing callback observes private already-cleared spans, modifies
  its private bytes, returns false; original live A/Z remain exactly zero.
  After-flip, after-draw, bad begin/count/index wrap, missing END, source alias all
  reject before callback. No fake success.
* make test-owned-point-renderer after separate audited CPU adapter delta
  links src/rsx_point_renderer.cpp and vp-mov-reference/vp.cpp **only into
  test harness**. Actual VP direct DP4/MOV and identity FP MOV, point size3,
  four nonoverlapping exact half-integer screen centers, actual
  ARGB/Z24S8 writes with depth LESS. Complete guest 16×16 A/Z and row
  padding checked against independent oracle: 36 point pixels,
  220 clear, exact Z24S8/padding, actual accepted draw/GET/REF,
  guest exit0, no present or flip. Invalid shader rejects via actual
  adapter; deliberate corruption after real renderer demonstrates
  padding guard (negative test). Adapter is **not part of this patch**;
  source hash in checkpoint BASE.txt.
* make test-public-point-bridge PRIMITIVES_ELF=/path/to/primitives.ppu.elf
  verifies pinned external original still #18574 at actual guest PUT,
  BEGIN_END POINTS, first scope start0/count4+END observed. Callback
  absent; 1,843,200 actual A/Z words = 7,372,800 bytes unchanged, no
  accepted batch/draw/frame. External ELF and binary captures not bundled.
