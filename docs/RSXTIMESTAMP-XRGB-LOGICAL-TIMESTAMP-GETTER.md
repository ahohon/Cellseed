# Explicit logical timestamp read of the accepted frame

The original pinned guest first completes a modeled XRGB framebuffer and
virtual headless completion, then queries cellGcmGetTimeStamp index 0 and
1. The reference ABI reads a BE64 local report timer at bank + 0x1400 +
16*index. This optional model admits only the two actually committed
entries after a matching captured/completed frame, guest DONE observation
and reset, valid report context and controls. Read the actual committed
field from guest memory, compare it against the logical-ordinal witness
and reject uncommitted/out-of-bounds/high bits/stale fields, including
padding. Do not write reports, change clock or fabricate values. The
read counter separately retains explicit logical timing taint; no physical
nanoseconds, presentation cadence or FPS may be inferred.

In the original pinned open rsxtimestamp ELF (SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4), the two
real getters return committed model ordinals 1 and 3. The guest then
continues to construct frame two; natural model-limit on the bounded
one-shot modern gcmSetFlip(context,index1) at PC0x1ff0398, NID0xdc09357e,
24,502 retired / 124 imports. PUT=GET0x10e4 REF=0xffffffff,
current=0x201011cc. Slot1 is zero from prior explicit completion, label255=1
and status WAITING after original reset. First capture remains; 58 words
queued (3 prior wait + 55 new CPU commands), no new PUT, no second frame.
The queue observer lists each exact word.

Primary reference:
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp
cellGcmGetTimeStamp reads a u64 at the corresponding local report timer.
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtimestamp/source/main.c
original separately reads both report timestamps after successful flip.

Run make test-xrgb-logical-timestamp or the original observer with
--sdk-flip-xrgb-logical-timestamp. These are explicitly modeled ordinals
and not measured PS3 timing.
