# Opt-in bounded seven-context LV2 synchronization
The default launch and every earlier profile keep their existing admission limits.
The new `--lv2-cell-page-thread-fifth-sibling-sync FILE [budget]` profile admits one main PPU,
one master and up to five actual joinable 4 KiB children created by that master. Each accepted
child has its own guest descriptor, initial stack, TLS and guard mappings. Only the parent
can join that specific child; the child is reaped only after its genuine exit and actual join.
No host threads or general PS3 scheduling semantics are implied.

The six-context profile's bounded FIFO/priority event-flag queues, staged set/cancel and
virtual deadline mechanism now support the additional admitted child. Earlier profiles retain
the same limits. The new owned fixtures verify five simultaneous set/cancel/timeout waits,
six simultaneous wakes/cancels/timeouts including the actual main waiter, atomic rejection
when that last wait's saved argument is deliberately invalidated by the observer, SINGLE and
alias refusal, unknown main priority refusal, both join orders, guest child faults,
and the newest child's genuine raw142 sleep and virtual deadline. No instruction counting
is converted to wall time; clock advancement occurs only after there is no runnable context
and all due publications are validated.

Pinned `RPCS3/ps3autotests` event flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled.
On this independent LV2 snapshot, its real fifth sibling request
(caller 0x1000002, argument 4, priority 1504, stack 4096, flags 1) succeeds. Six workers exist,
five actual flag waits remain pending, and the original first sibling's one-second sleep
genuinely completes at virtual time 1000001 us after no runnable contexts remain.
The original naturally stops on an unsupported PPU opcode 0x7c0b492e, PC 0x114ec, at 176739
retired (main 175326, master 1135, siblings 94/46/46/46/46). Exact 1881/2790 TTY bytes are
verified; no extra bytes, join, flag set wake or process exit occurred. Further PPU instruction
support in an integrated build requires a new natural observation, not an asserted old stop.
