# Explicit bounded raster register state (delta 0.33)

Opt-in `--lv2-cell-page-gcm-raster-state` extends the 0.32 GCM first-segment
profile with a small real raster register snapshot in the FIFO consumer.
All previous profiles still accept only NOP and exact SET_REF. No shader,
draw, render target, clear execution, flip, IRQ, present, or GPU renderer.

Public reference sources:
* [RPCS3 RSX method enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h)
  specifies register byte offsets 324 color mask, 370 MRT mask, A00/A04
  viewport horizontal/vertical, 394/398 clip min/max, A20..A3C viewport
  offset/scale, 1D90 color clear value, A74 depth enable and A6C depth func.
* [RPCS3 RSX decoder](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_decode.h)
  defines viewport low16 origin/high16 extent, clip/offset/scale float
  payload, color channels, depth enable and comparison functions.
* [RPCS3 RSX methods](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_methods.h)
  uses these registers as state, not as immediate drawing instructions.

Independent implementation records exact optional raw words of these specific
registers only; decoded interpretation is not yet handed to a renderer.
Absent words mean no committed value, not guessed hardware defaults.
Narrow range checks: color mask bytes 0/1, MRT mask bits4..15, positive
viewport extent and extent+origin<=4096, finite clip/viewport-transform
floats, bool depth enable, compare enum 0x200..207, arbitrary clear color.
Only ordinary incrementing packets with valid count, alignment and no
reserved/non-increment/branch bits. No shaders or synchronization side
effects. Stream reads through actual guest IO mapping. Entire PUT batch
is staged by value along with NOP counters and SET_REF/GET. On any failure
the entire batch is rejected with all prior committed state/GET/REF
unchanged; diagnostic first offending method/header/value and count of
fully staged state packets/words is never a commit count. A successful
state-only batch changes state and GET, not a rendered frame.

Tests: make test-raster-state generates state-only guest ELF #154 exit0,
eight real state packets/17 writes plus NOP and SET_REF, then ten
negative scenarios: draw, flip, bad mask, bad MRT, zero viewport, NaN,
invalid comparison, nonincrement packet, truncated packet, mixed
valid/unsupported contiguous range. Each failure also stages state
replacement and a new REF, verifies prior accepted state/GET/REF preserved.
Independent C++ checks all register words including eight viewport values,
all stats and atomicity: 230 assertions/11 cases. Old profile stops on
first color-mask method.

Optional public proof make test-public-raster-state PRIMITIVES_ELF=/path/to/primitives.ppu.elf
requires separate newer FPU PPU core; no CPU delta in this patch. Original
pinned ELF still reaches same actual guest PUT write #18574, PC0x13dc0;
110 packets submitted but *none* committed. Previous first unsupported
register 324 now validates. New exact transactional rejection is
transform-program-load method 1e9c at IO0x1088/header00081e9c, after
9 complete state packets/25 words staged, zero committed,
PUT1554 GET1000, no accepted batches/draw/frame. Transform program
upload needs explicit independent implementation; raw write is not treated
as success. External ELF and binary captures not bundled.
