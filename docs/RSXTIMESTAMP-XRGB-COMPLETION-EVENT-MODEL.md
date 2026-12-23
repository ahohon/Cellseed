# Explicit virtual completion event for one already captured guest XRGB frame

This optional diagnostic layers on the first guest PUT XRGB capture, separate
reference wait enqueue and virtual PPU poll sleep. The primary SDK sample and
guide separate status/reset/poll and wait enqueue from the flip. The independent
reference cellGcmResetFlipStatus sets waiting, cellGcmGetFlipStatus reads state,
and its flip event resets all 16 bytes at reserved semaphore offset 0x10,
as well as independent real-emulator event notifications. This bounded profile
models only the device-owned slot and logical status; it does not implement
those notifications, IRQ, callbacks, real presentation, vblank or cadence.

Caller must schedule explicit due time inside the accepted original PPU sleep,
with matching selected buffer and actual flip IO. No default due time. Validate
ownership, captured RGB from guest local backing, matching live attachment
and depth, original flip and queued wait, callback, GET/PUT/REF, report field
values and owned backend label, and all four reserved words at both schedule and
delivery. Monotonic virtual advance cannot pass the scheduled due time.
A distinct explicit delivery at exactly due clears only the reserved 16-byte
slot and sets DONE; the PPU sleep remains pending until its own deadline.
Stale, foreign, early, duplicate and modified data refuse without partial
completion. The record carries sticky raw-X and logical-timing-only taint.
The guest may query DONE then reset WAITING; the record remains and may
not be reused to complete another frame.

On the unchanged pinned original rsxtimestamp ELF (SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4), first
accepted/captured modeled RGB and queued wait proceed as before. At first
real PPU polling sleep, the diagnostic caller explicitly selects virtual
due=137us; earlier delivery is rejected. At due, the logical event resets
slot1, sets DONE, no IRQ or present. PPU sleeps until its guest deadline
200us. It naturally queries DONE, resets WAITING, and reaches unhandled
cellGcmGetTimeStamp(0), NID0x5a41c10f (22,232 retired / 120 imports,
PC0x1ff0218). PUT=GET0x10e4, current=0x201010f0, REF=0xffffffff,
label1=0, backend label255=1, clock 200 virtual us, one accepted publication.
This is not physical timing and no second frame or God of War III.

Direct tests cover two caller-chosen times 137 and 101 virtual us, rejected
wrong target and time, stale live RGB/depth/report/label/GET/old flip/new
wait and callback, foreign caller, early/duplicate event, no time skip,
independent PPU sleep/wake, guest DONE query then reset, predecessor refusal.
Run make test-xrgb-completion-model and original observer
--sdk-flip-xrgb-completion.

Primary sources:
- PSL1GHT pinned 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca
  https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtimestamp/source/main.c
- https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/rsx.h
- https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp
- Historical reference implementation (retrieved source snapshot)
  https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_rsx.cpp
  case 0xFEC reset 16-byte reserved slot on flip notification. This excerpt
  describes reference behavior, not independent hardware measurements.
