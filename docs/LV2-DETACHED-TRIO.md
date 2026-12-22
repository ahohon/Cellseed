# Opt-in three concurrent detached slots
New `--lv2-cell-page-thread-detached-trio FILE [budget]` extends the two-detached-slot
profile with one additional guarded 4 KiB stack/TLS worker region, available only for new
main-created detached requests after the original master has actually been joined.
Earlier profile capacity, logical IDs and stop boundaries remain unchanged. The additional
region cannot be used as an extra original master-created sibling.

Actual detached requests may occupy the reaped master slot or either additional detached
slot. Each real wrapper exit releases only the corresponding TLS and stack; a later generation
gets a new ID and pristine TLS when it reuses a genuinely reaped slot, while the other
actual guest contexts remain independently live. The total limit of four detached generations
is unchanged. The original five joinable zombie stacks and IDs are never reaped merely to
make room. Registered synchronization objects keep actual owner IDs, not physical slot numbers.

Owned guest fixtures exercise three actual concurrent detached IDs, distinct mapped storage,
all three choices of physical-slot reuse while the other two guests genuinely sleep,
out-of-order wrapper cleanup, stale-generation and foreign-zombie joins, fourth concurrent
create refusal, main process-exit refusal with active children, third child's raw41 and invalid
TLS refusals, and actual third-slot event flag set/cancel/finite timeout with unchanged
pending output until the genuine publication.

Pinned public `RPCS3/ps3autotests` event-flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled.
Actual 242276 retired instructions (213421 main, 27638 original master/reused first slot,
five original siblings 214 each, second detached 106 and third detached 41).
Three genuine detached generations receive distinct fresh IDs 0x1000008..0x100000a
and remain live. Third guest (context 8) actually queues a flag wait; first detached ID
0x1000008 actually owns the registered mutex at 0x20920. The next genuine detached request
(caller 1, id_out 0xd0100d60, descriptor 0x20088, arg 0, priority 1500, stack 4096,
flags 0) is refused because the bounded slots are live; result memory retains the
accepted ID 0x100000a. Exact 2535/2790 reference TTY bytes; no extra bytes, detached
termination, fake wake, join or process cleanup is claimed.
