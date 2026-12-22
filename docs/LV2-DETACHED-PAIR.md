# Opt-in two concurrent detached slots
New `--lv2-cell-page-thread-detached-pair FILE [budget]` preserves every earlier profile's
capacity and exact behavior. It extends the one-detached-slot profile with one additional
guarded 4 KiB stack/TLS worker region, available only for new main-created detached requests
after the original master has actually been joined. It cannot be used as an extra original
master-created sibling.

Both physical slots are independently mapped and can be reaped by their actual user-mode
exit wrappers, independent of creation order. Logical IDs remain fresh across reuse of either
slot; a still-running detached context or original joinable zombie cannot be overwritten.
The earlier bounded total of four detached generations and restriction against joining a
detached identity remain unchanged. The primary ABI and cleanup evidence is unchanged from
the one-slot profile (RPCS3 sys_ppu_thread.h, sys_ppu_thread.cpp and sys_ppu_thread_.cpp).
Original zombie stack/ID state is kept until real orphan join or guest process teardown.

Owned fixtures demonstrate two actually concurrent distinct IDs/TLS/stack maps, real
detached wrapper cleanup, reuse of either actual reaped slot while the other guest remains
sleeping (fresh ID and separate virtual deadline), rejection of stale prior generations,
foreign zombie join from the second occupant, raw exit and wrong TLS refusal, third
concurrent create capacity refusal, and actual process-exit refusal while workers remain live.
The prior profile still refuses the second concurrent detached create.

Pinned public `RPCS3/ps3autotests` event-flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled.
Actual 242076 retired instructions (213368 main, 27585 original master/reused first slot,
five original siblings 214 each, second detached slot 53). Both genuine main-created detached
requests are accepted as distinct logical IDs 0x1000008/0x1000009; actual total detached
retirement is 159 instructions, both remain live. Five original zombies are retained,
no detached exit or process reap occurs. The next genuine main detached request
(id_out 0xd0100d60, descriptor 0x20088, arg 0, priority 1500, stack 4096, flags 0) is refused
because both slots remain occupied; output ID remains the accepted 0x1000009.
Actual TTY exactly matches 2535/2790 reference bytes, no new TTY bytes are claimed.
