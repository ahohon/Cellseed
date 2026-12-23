# Explicit bounded sequential XRGB guest-frame lifecycle

Layer on the verified single-frame logical completion and report getter
profiles. This is a separate opt-in two-frame extension, not unrestricted
rendering. First accepted and captured frame, host-scheduled completion,
guest DONE observation/reset and reads of both committed logical reports
must all be verified before a second owned display buffer can be selected.
Selection is by actual registered descriptor and recorded guest flip ID;
it must be distinct and nonoverlapping with the first color target. The
first buffer's lower RGB must still match its captured bytes. Inactive
MRT B/C/D remain the original first target placeholders as specified by
the SDK sample (only active A changes); they are never writable targets.
Reject new active color or depth regions overlapping first color.

For the next actual guest publication, validate the prior unpublished
incrementing semaphore offset/acquire pair, with the reserved slot already
zero from the explicit prior logical completion. Consume it only as part of
the entire accepted new transaction, no partial GET, and never write slot1
in this path. Stage new report0 -> RGB+Z/S clear -> report1, new owned
backend label (fresh value, prior label intact), and canonical final actual
guest flip for the selected distinct buffer. Model ordinals progress from
1/3 to 4/6, not physical durations. Verify previous report records before
overwriting only the staged report fields; retain first report/clear/label
model history and first RGB capture. No commit of a partial tail, stale
label, missing flip, wrong descriptor, overlap or malformed packet.
Host latch copies actual committed lower RGB into separately preallocated
second storage, preserves raw X taint and first capture, and does not
complete second flip or schedule any event. Third publication refused.

Owned regression fixtures exercise arbitrary different registered IDs
0->7 and 2->5, distinct memory, wrong/same/overlapping descriptor, stale
slot, incorrect inactive aliases, missing flip or trailing NOP, predecessor
refusal; compare first buffer raw words and original second/depth backing
on failure, model history, new report/label and captured bytes. These are
test fixtures, not a game.

Actual pinned original rsxtimestamp ELF (SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) continues
after first model completion and logical report reads. At 24,502/124 the
guest's second flip selects registered buffer1, actual FIFO enqueue
followed by its own STW PC0x11790 opcode0x913f0000. At 24,566 retired /
126 imports the second real PUT is accepted, GET=PUT=0x11d4/current
0x201011d4 REF=0xffffffff, slot1 clear, backend label255=2, logical
reports 4/6, guest WAITING. The second buffer at 0x0f1f6f80 is 1280x720;
921,600 pixels actual RGB fd0200 and matching Z24S8, all raw first
buffer0 XRGB words unchanged. Both captures carry raw-X and logical-time
taint, no second DONE, physical vblank/IRQ/present, game or FPS.
Observer halts immediately after the second accepted actual PUT and
separate host readback. The proof archive includes verbatim RGB/XRGB/Z
bytes, full observed second FIFO, and PNG decoded losslessly from RGB.

Primary SDK sample and ABI references (same sources as predecessor):
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtimestamp/source/main.c
SDK double-buffer lifecycle, first inactive alias, subsequent target A,
clear, report/label/flip and ordered separate poll/reset.
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp
Reference enqueue/wait/report shape, not hardware timing.

Run make test-xrgb-sequential-frames and original observer
--sdk-flip-xrgb-two-frame [capture-prefix]. All validations are limited to
this explicitly owned synthetic clear model, not general PS3 games.

The later same-version [repeatable original guest epoch model](RSXTIMESTAMP-XRGB-REPEATABLE-EPOCHS.md) and independent [owned triangle bridge](RSX-OWNED-TRIANGLE-BRIDGE.md) remain explicit opt-ins.
