# Explicit headless reference wait enqueue after first XRGB readback

The pinned original rsxtimestamp guest genuinely publishes 57 FIFO words;
the separate XRGB readback model accepts the batch and captures live RGB.
With no additional profile, subsequent guest execution reaches the natural
unhandled void cellGcmSetWaitFlip export NID 0x983fb9aa (21,972 retired /
112 imports, PC 0x1ff04c8). GET=PUT=0x10e4, current=0x201010e4,
slot1=0x1337c0d3, label255=1, WAITING, virtual clock zero.

A separate explicitly installed reference-model enqueue admits only the
captured owned single-frame context, coherent guest PUT/GET/REF, matching
recorded flip and validated writable mapped segment. Validate the full
three-word range before writing the incrementing offset/acquire header
0x00080064, slot offset 0x10, and equality value zero. Advance guest current
by 12 bytes, preserve all argument registers (void ABI), retain a one-shot
enqueue witness. Both owned standard-memory and explicitly owned second
mmapper RSX IO backed ranges are supported; the latter specifically checks
the entire declared owned IO backing, exact per-word IO offsets and writable
range coverage because generic data_prefix intentionally excludes it.
No PUT/GET/REF, slot1/label255, status, virtual clock, callback, physical
vblank/IRQ, blocking success or FIFO consumption is performed.

The original then queues (not publishes) the 3 wait dwords, reads the
backend label, polls flip status exactly once (still WAITING), and
naturally stops at raw syscall 141 (usleep(200)), PC 0x214a4, after 22,140
retired / 117 imports; current=0x201010f0, GET=PUT=0x10e4, REF=0xffffffff,
slot1=0x1337c0d3, label255=1, no virtual time or DONE. The prior 57-word
publication remains accepted, the new wait packet is unpublished. No
completion, second frame, game, timing or FPS claim.

Direct fixtures check successful and refused one-shot imports, precursor
refusal, before capture, wrong context and high bits, stale controls and
flip, corrupted callback, cursor near end, actual zero-NOP-filled guest
batch with eight-byte margin refusal and exact 12-byte margin admission.
The last two controls reach the boundary through actual guest stores and
accepted FIFO, not host-written GET/PUT. All failures preserve suffix,
current, guest args, controls, reserved slot1, previous backend label and
clock. No guest status changes.

Primary sources:
- PSL1GHT pinned 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca
  https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtimestamp/source/main.c
  finishFrame orders guest flip request, flush, wait enqueue, label polling,
  status polling and reset separately.
- https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp
  cellGcmSetWaitFlip emits offset/acquire with slot offset 0x10 and value 0;
  reference implementation, not a physical calibration.

Run `make test-xrgb-wait-flip-enqueue`. Original externally supplied pinned
ELF SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4;
`build/psl1ght_initial_tls_lwmutex /path/to/rsxtimestamp.elf --sdk-flip-xrgb-post-put`
or `--sdk-flip-xrgb-wait-enqueue` for direct comparison. The existing
`--sdk-flip-xrgb-readback` remains halted immediately after first accepted PUT.
