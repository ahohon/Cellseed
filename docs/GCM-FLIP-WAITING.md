# Explicit waiting-only flip status (delta 0.31)

Opt-in `--lv2-cell-page-gcm-flip-waiting` adds a real status transition
on a backed first-segment context, on top of 0.30. Previous profiles are
unchanged. No completion, timing, IRQ, present or submission is implemented.

Primary ABI:
* [PSL1GHT rsx/gcm_sys.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/gcm_sys.h):
  void gcmResetFlipStatus, u32 gcmGetFlipStatus, resetting is required to
  poll for subsequent flips.
* [RPCS3 Cell GCM implementation](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp):
  reset marks WAITING, query returns current status.
* [RPCS3 GCM enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h):
  WAITING=1, DONE=0. Only explicit WAITING is supported; initial status
  unknown because no completion or renderer initialized. Query before reset
  stops; repeated resets remain waiting. Reset is void, preserving r3.

Tests: make test-flip-waiting builds a real compact guest, verifies two
reset and query calls, status1 and preserved r3, 126 instructions exit0.
Query before reset and reset before context fail explicitly; actual flip
command still stops unsupported. Previous profile stops at reset import.
make test-public-flip-waiting PRIMITIVES_ELF=/path/to/primitives.ppu.elf
requires separately tested newer FPU PPU core; pinned external ELF
naturally advances from reset (#18470) to _cellGcmSetFlipCommand (#18512,
41 imports), waiting reset=1, no FIFO publications or frames.
