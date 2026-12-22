# Explicit GCM display setup profile (delta 0.28)

The new opt-in command `--lv2-cell-page-gcm-display-setup` builds on 0.27
virtual-video metadata and backed first FIFO segment. Previous profiles are
unchanged. This is display *configuration*, not a flip, scanout, IRQ, timing
or rendering service.

Public ABI sources:
* [PSL1GHT rsx/gcm_sys.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/gcm_sys.h):
  void gcmSetFlipMode(u32), constants 1 HSYNC, 2 VSYNC, 3 inaccurate HSYNC;
  gcmSetDisplayBuffer(u8 id, u32 offset, u32 pitch, u32 width, u32 height)
  with pitch bytes, dimensions in pixels, ID 0..7.
* [RPCS3 Cell GCM implementation](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp):
  SetFlipMode writes requested-vsync state only; SetDisplayBuffer stores the
  actual descriptor, rejects ID>7 with CELL_GCM_ERROR_FAILURE.
  No claim of console validation.

Only a live first-segment context admits these calls. SetFlipMode stores
the requested enum without creating a scheduler event and is a void export:
r3 is preserved. No default completed flip. SetDisplayBuffer retains 8
optional descriptors referencing actual allocated guest local-memory offsets.
The bounded mode supports packed 32-bit display buffers, positive dims
<=4096, alignment 4, pitch >= width*4 and <=16 KiB, and the complete pitched
region inside the current real local allocation. Offset/pitch/dims validated
before any update, using widened multiplication and subtraction. Unsupported
regions stop with model-limit, not an invented platform status; invalid ID
returns verified GCM failure. The guest is free to write the underlying VRAM;
there is no pixel transfer or host display. _cellGcmSetFlipCommand and other
flip/status/event operations are still unhandled.

Tests:
* `make test-display-setup` generated compact guest runs 155 instructions
  and exits 0. Requests mode2→1, registers buffers 0 and 7 (the latter at
  the exact end of backed local VRAM), checks void r3 and actual guest VRAM
  write/read at the first and last word. ID>7 returns actual failure;
  eight invalid bounds cases stop without changing prior descriptors;
  preinit and invalid mode stop; actual flip import remains unsupported.
  Previous 0.27 profile stops at SetFlipMode.
* `make test-public-display-setup PRIMITIVES_ELF=/path/to/primitives.ppu.elf`
  is for the merged 0.25 PPU core; validates pinned and unchanged external
  ELF SHA. 0.27 naturally stops at SetFlipMode #4103. 0.28 resumes the
  original program through mode2 and two distinct VRAM display descriptors
  (offsets 0 and 0x384000, pitch5120, 1280x720), then stops on FCFID
  at #5092, 34 imports, pc 0x11d4c, opcode 0xfc006e9c. The standalone
  GCM chain still stops on LFS before display setup, since it lacks separate
  PPU deltas. A provisional newer PPU diagnostic is deliberately excluded
  from this delta and proof.
