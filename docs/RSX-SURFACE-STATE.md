# Explicit local DMA / surface descriptor state (delta 0.39)

Opt-in `--lv2-cell-page-gcm-surface-state` extends the bounded 0.38
fragment binding. No clearing, color/depth memory writes by the RSX consumer,
draw, shader execution, synchronization, IRQ, present or rendered frame.
Previous profiles unchanged.

Public ABI:
* [PSL1GHT commands_impl.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/librsx/commands_impl.h),
  SetSurface writes exact local DMA/context handles, six-word format/pitch/
  offsets packet, depth pitch, four-word other color pitches/offsets,
  target, window offset, clip dims, shader window. Format dimensions use
  floor(log2), clip encodes actual width and height.
* [PSL1GHT gcm_sys.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/gcm_sys.h):
  local DMA handle0xfeed0000; main0xfeed0001 not admitted here.
* [RPCS3 method enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h):
  DMA color A/B/C/D/Z methods0x194/18c/1b4/1b8/198, target A=1,
  format A8R8G8B8=8, depth Z24S8=2, pitch type1, single sample0.
  [RPCS3 decoder](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_decode.h)
  confirms bit layouts of format, clip, target, window, pitch and offsets.

Only an actual backed local handle for each slot, 64-byte-aligned positive
pitches <=16 KiB, aligned offsets within real local allocation, linear
A8R8G8B8 + Z24S8 single sample targetA, clip origin0 positive dimensions
<=4095 and matching floor(log2) format fields, zero window offset and
raw known shader window 0x1000|height. Inactive B/C/D only known local
placeholders offset0/pitch64; not treated as full surfaces. Active A and Z
pitches >= width*4; exact byte extent = (height-1)*pitch+width*4;
each full extent backed, no overlap A/Z. DMA-only group may commit a
real handle (complete=false). Any descriptor group must be complete and
validated at its boundary before another method or at batch end. No
partial descriptor/invalid offsets silently accepted. Unsupported method
rejects **entire** transaction, including all earlier staged registers,
GET, REF and any descriptor. Surface state does not touch backing pixels.

Targeted test generates real guest complete 64x32 surface, active color
and depth 8,192 bytes each and separate backing, five DMA handles,
11 packets/21 writes, guest canaries at first/last words of both surfaces.
Positive DMA-only case records handle without claiming complete surface.
Invalid incomplete descriptor, clear/draw/flip, DMA/format/target,
pitch/offset/overlap/log2/clip/origin/inactive/window and shader-window
cases stop; C++ observer checks previous surface, FP/raster/REF/GET and
guest-memory canaries unchanged. Previous profile stops at first DMA.
Optional public test `make test-public-surface-state PRIMITIVES_ELF=/path/to/primitives.ppu.elf`
verifies pinned original unchanged (base 0.36 core plus 0.37/0.38 deltas).
Original #18574 stages all 11 surface packets/21 words, complete candidate,
then exact CLEAR_SURFACE rejection header0x00041d94 method0x1d94 value0xf1
IO0x11f8. PUT1554 GET1000, zero accepted batches/clears/draws/frame.
External ELF and binary captures not bundled.
