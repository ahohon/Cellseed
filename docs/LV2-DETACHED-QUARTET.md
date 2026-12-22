# Opt-in four concurrent detached slots
New `--lv2-cell-page-thread-detached-quartet FILE [budget]` extends the detached trio with
one additional guarded 4 KiB stack/TLS worker region, available only for new main-created
detached requests after the original master has actually been joined. Previous profile
limits and observed stops remain unchanged. The additional region is not available to the
original master for new siblings. The existing limit of four detached generations and
fresh logical ID/creator-ID checks are retained.

The four real detached contexts may wait on the same flag, sleep, or use the existing
bounded owner-aware mutex with one actual waiter. The newest slot's flag waits are stored
and completed through the same validated queue mechanism; two genuine same-object waits
can be atomically set, canceled or time out. Actual mutex ownership is identified by the
fresh guest thread ID rather than by a reusable physical slot. Owned fixtures prove a
real queued mutex acquisition by the fourth detached thread behind the first detached
owner, an actual unlock transferring ownership to the fourth ID and actual subsequent
unlock and exit. A held-mutex wrapper exit is refused. No arbitrary multi-mutex-waiter,
joinable-cancel worker or extra detached generation is silently admitted.

Other owned tests prove four concurrent distinct stack/TLS/ID mappings, actual wrapper
cleanup, old master/stale creator and detached joins refused, raw41 and invalid TLS refused,
two real same-object flag wakes/cancels/timeouts, fifth detached/joinable capacity refusals,
and main process-exit refusal with active children. Earlier trio profile and original
five-sibling admission remain unchanged.

Pinned public `RPCS3/ps3autotests` event-flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled.
Actual 242433 retired instructions (213474 main, 27691 master/reused first slot,
five original siblings 214 each, second detached 116, third 41, fourth 41).
Four genuine detached IDs 0x1000008..0x100000b remain live; two actual flag waiters
(contexts 8 and 9) and one actual mutex waiter (context 7, ID 0x1000009) are registered.
The actual mutex owner is ID 0x1000008, control address 0x20920. The next genuine main
joinable create (caller 1, id_out 0xd0100d60, descriptor 0x20078, arg 0, priority 1500,
stack 4096, flags 1, name pointer 0x1c020) is refused; returned output remains ID
0x100000b. Five original zombies remain mapped with released TLS; neither detached
exit nor zombie cleanup has occurred. Actual TTY matches exactly 2535/2790 reference bytes.
No extra TTY, fake wake, join, identity or process exit is claimed.
