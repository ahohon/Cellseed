# Explicit first virtual PPU poll sleep, not flip completion

After the verified first accepted XRGB framebuffer and separate wait enqueue,
original rsxtimestamp reaches its first waiting status poll and raw syscall
141 with u32 200 microseconds. The SDK guide and original sample prescribe
poll/sleep, not timing or a physical completion guarantee. The raw timer ABI
and existing virtual timer wait are reused in this limited optional profile.

Only after the first actual waiting query with a captured single frame and
a coherent recorded unpublished wait, admit one 200us PPU timer request.
The harness may supply a monotonic time not past the deadline. Early or
foreign polling cannot consume the event; at deadline the validated original
CPU resumes with r3=0, no instructions retired by a zero-budget resume.
Preserve slot1's four words, the live backend label, queued command words,
PUT/GET/REF, current pointer and flip WAITING; the second 200us request
remains unsupported. Tampered resume PC, reserved slot or wait packet
refuses; no new DONE, event, IRQ, present or physical time bridge.

On the pinned original ELF (SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4):
first timer wait at 22,140 instructions/117 imports, original unchanged
status, clock=0. Harness advances explicitly to 199us, observes wait, then
to 200us and consumes only PPU sleep. Guest queries WAITING again and
naturally stops at its second raw141 usleep(200) (22,254 instructions /
119 imports, PC0x214a4, clock=200 virtual us, waiting queries=2, DONE=0).
PUT=GET=0x10e4, current=0x201010f0, REF=0xffffffff, slot1=0x1337c0d3,
backend label255=1. No physical vblank/timing, frame two or game.

Direct tests cover successful request/wake, nondeadline and nonmonotonic
clock rejection, no waiting query or wrong duration, second request,
foreign CPU/memory, stale PC/label/packet, predecessor refusal.
Run make test-xrgb-poll-sleep and observer --sdk-flip-xrgb-poll-sleep.

Primary:
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtimestamp/source/main.c
https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/rsx.h
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp
