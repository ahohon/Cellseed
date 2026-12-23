# Explicit SDK enqueue model and first real guest PUT publication attempt

This opt-in model handles the modern signed-result `gcmSetFlip(context,u8)`
NID 0xdc09357e as a single first-segment flip-command enqueue. Pinned
PSL1GHT public gcm_sys.h documents enqueueing a display buffer; the original
example separately calls rsxFlushBuffer. The independent RPCS3 reference
gcmSetPrepareFlip has a modern default-context PUT increment side effect
which is distinct from full flush. This bounded profile intentionally models
SDK enqueue-only semantics, not that reference side effect or a calibrated
hardware result. The old void append profile is unchanged. There is no
implicit service, callback, rollover, wait completion, interrupt or present.

Only existing explicitly owned second-mmapper IO, initialized and waiting
flip state, registered buffer and current matching a guarded first-segment
context with coherent unconsumed PUT=GET and fully mapped command words
are admitted. The eight-byte end margin is conservative; the unsupported
boundary and duplicate requests fail explicitly rather than invoke an
unimplemented callback. The signed invalid-buffer error 0x802100ff for
u8 IDs 8..255 preserves queued words. Out-of-width IDs fail at model limit.
Validate all fields before writing BE header 0x0004feac and buffer ID and
advancing the context current by 8. Success returns 0. No update to
PUT/GET/REF, report or label, or accepted-publication count occurs.

Sources:
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/rsx/gcm_sys.h
- https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp
- https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/gcm_enums.h

Direct controls include registered buffer0 and 7, invalid/unsupported IDs,
missing display registration, wrong context, duplicate, no waiting reset,
conservative end refusal, disabled profile, invalid TLS and foreign CPU.
Compare the existing FIFO prefix and suffix, full argument registers,
append count, controls and label against pre-call snapshots.

On the unchanged pinned open rsxtimestamp ELF (separately supplied, SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) the real
first gcmSetFlip at retired21,887 appends the two command words to the
guest's existing 55 dwords and returns success in this explicit SDK model.
The guest continues through two real imports including address-to-offset,
then **its own** STW at PC0x11790 opcode0x913f0000 attempts PUT=0x10e4,
after 21,951 retired instructions /111 import calls. The strict FIFO
consumer refuses the first real QUERY_GET (IO0x1000 header0x00041800,
method0x1800, value0x01000000) atomically, zero staged packets and writes.
GET remains 0x1000, REF=0xffffffff, no accepted publication, label255 still
zero, waiting status unchanged. Context current=0x201010e4; both exact
stdout/RAMFS 119-byte logs remain. No actual frame, game or present/FPS.

Run `make test-public-psl1ght-rsxtimestamp-sdk-flip PSL1GHT_ELF=/path/to/rsxtimestamp.elf`.
Prior `--pad-info` remains at the first gcmSetFlip boundary with no PUT move.
