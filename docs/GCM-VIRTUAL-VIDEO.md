# Explicit virtual-video metadata profile (delta 0.27)

Run `cellseed --lv2-cell-page-gcm-virtual-video primitives.ppu.elf 12000` only
for a bounded virtual output on top of the existing first-segment GCM profile.
The default and every previous profile continue to reject these new imports.
There is no physical display configuration, actual vblank, IRQ, flip, FIFO
draw execution, or rendered frame. The default 720p declaration (59.94 mask,
RGB, progressive, 16:9, packed 32-bit pitch 5120) describes the virtual output,
not a measured console or a host monitor.

Independent ABI references:
* [RPCS3 Cell video source](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellVideoOut.cpp)
  and [header](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellVideoOut.h).
* [PSL1GHT public video header](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/sysutil/video.h)
  and [named exports](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/sprx/libsysutil/exports.h).

State NID 887572d5 has 16 bytes: output state +0, color +1, mode bytes
+8..11 (res, scan, conversion, aspect), BE16 refresh +14. Preserve reserved
+2..7 and +12..13. Use the Cell reference enabled state 0; PSL1GHT
VIDEO_STATE_ENABLED says 1 while the reference output-state enum says 0.
This discrepancy is not verified on hardware; the original primitives
reads resolution ID, not the state byte. Primary output 0/device 0 only.

Configure NID 0bae8772 takes an input config (bytes res/format/aspect at +0..2,
BE32 pitch +12) and commits durable virtual metadata only for known 720p/1080p,
32-bit packed formats 0/1, aspect 0..2, null option and nonblocking wait=0.
Pitch must be 4-byte aligned, at least width*4 and <=16 KiB. Invalid options,
secondary output, other format/aspect/pitch semantics stop rather than fake
mode events. Verified error cases (null, pitch zero, disallowed stereo IDs,
unsupported resolution) return the reference error codes. No guest config
input writes. GetConfiguration NID 15b0b0cd writes the same metadata with
zero reserved bytes and an optional zero option block, validated against
overlap and read-only/unmapped memory before any write. Neither read/write
output may overlap internal device/context backing.

Tests:
* `make test-virtual-video`: original generated compact guest changes mode
  to 1080p, saves format 1/aspect 4:3/pitch 7680, reads the persisted
  configuration, checks zeroed/preserved reserved fields, optional value
  and canaries; exit0 (192 retired). Prior profile stops on GetState.
  20 negative cases validate no side effects on storage or metadata.
* `make test-public-virtual-video PRIMITIVES_ELF=/path/to/primitives.ppu.elf`:
  optional pinned external SHA verification, no bundled/modified ELF.
  Previous 0.26 stops on GetState at #3955. New profile actually resumes
  original code (GetState #3955, GetResolution #3979, Configure #4051
  with 720p XRGB auto aspect and pitch5120, repeat GetState #4073),
  standalone core stops at LFS #4090; merged 0.25 PPU core with this delta
  stops on cellGcmSetFlipMode (4ae8d215) #4103. Use
  VIRTUAL_VIDEO_PUBLIC_MODE=--virtual-video-merged for that specific merged
  core. Neither path publishes a FIFO packet or produces any frame.
