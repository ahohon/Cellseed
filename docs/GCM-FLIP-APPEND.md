# Explicit old flip-command append (delta 0.32)

Opt-in `--lv2-cell-page-gcm-flip-append` extends the bounded waiting-only
flip status profile with an authentic legacy command append. Earlier
profiles continue to reject the export. No completion, timing, IRQ, present,
FIFO consumption or host rendering is implemented.

Primary ABI:
* [RPCS3 Cell GCM implementation](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp)
  implements void _cellGcmSetFlipCommand(ctx,id) via gcmSetPrepareFlip&lt;true&gt;:
  make_command advances current, writes header and id, and only the non-old
  API updates PUT itself. 
* [RPCS3 GCM enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h)
  specifies GCM_FLIP_COMMAND=0xfeac&gt;&gt;2, hence one-parameter header
  0x0004feac. PSL1GHT [rsx public ABI](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/gcm_sys.h)
  describes flip as enqueueing a framebuffer id previously configured with
  SetDisplayBuffer.

Only an existing validated first-segment context, an explicit waiting reset,
an actual registered display descriptor, aligned and mapped current, and
two fully writable command words within the segment are admitted. No
rollover callback or alternate context. Commit actual guest BE words
header/id and advance current by 8; preserve r3 (void). Neither PUT nor
GET nor flip status is updated by the append. Guest control-register PUT
writes are actual guest publications; the existing strict FIFO consumer
rejects unsupported packets atomically and never fabricates completion.
Log distinguishes guest PUT, consumer GET and executed=0; the existing
mapped_fifo publishes counter is accepted/consumed batches, not guest
attempted PUT updates.

Tests:
* make test-flip-append: generated guest 153 retired, exit0; verifies old
  void ABI, actual two words and current advancement, PUT/GET unchanged.
  Six negative cases reject preinit/unreset/unregistered/wrong context/
  invalid id/segment end. Observer checks 621 assertions on six real
  guest cases, verifies actual sentinel words/current unchanged on failure.
  Separate actual guest PUT write of appended flip is rejected, GET stays
  at 0x1000. Prior profile still stops on legacy export.
* make test-public-published-fifo PRIMITIVES_ELF=/path/to/primitives.ppu.elf
  on separately tested newer FPU PPU core; CPU delta not part of this patch.
  Pinned original has 0.31 stop at old flip export #18512; with 0.32 it
  appends 0x0004feac, id0 at EA0x3010154c, current=0x30101554, then
  actual STW PC0x13dc0 opcode0x901c0000 writes PUT=0x1554. Consumer GET
  remains 0x1000 because first method header0x00040324 payload0x01010101
  is unsupported. Entire real 1364-byte batch / 110 packets rejected with
  model-limit, #18574 retired / 43 imports. Observer validates read-only
  guest bytes and checks no accepted batch or frame. The external ELF and
  private binary capture are not bundled; logs document the observation.
