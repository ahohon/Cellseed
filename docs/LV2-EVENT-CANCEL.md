# Isolated private event flag cancel (no queued waiters)

Opt-in `--lv2-event-flags-cancel` and `--lv2-cell-page-event-flags-cancel`
extend the timed single-CPU private flag profile; all older profiles remain
unchanged. Raw syscall 132 accepts a 32-bit flag ID and optional aligned
writable 32-bit count output. A live private object with zero possible waiters
returns success and zero count. A stale/invalid ID returns ESRCH, zeroing
valid count output. Invalid nonnull output is rejected EFAULT without mutation.
Pattern, ID, and other objects never change. The profile admits only one
CPU and one memory space. A finite wait suspends that CPU, so it cannot make
a cancel call while pending; another CPU is rejected. Any pending/blocked
or RSX context reaching cancellation is a model-limit, not a fake wake.
No implementation of cancelling/waking a real waiter, thread creation,
join, scheduling, IPC, or asynchronous interrupts.

ABI sources: [RPCS3 syscall map](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp),
[sys_event_flag_cancel implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.cpp)
and [header](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.h).
PSL1GHT's public header tree has event queue and MARS task flag definitions,
not the same LV2 event flag cancel wrapper; those unrelated ABIs were not
used. The pinned [public ps3autotests event flag test](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_event_flag)
provides the hardware-derived invalid-ID statuses. Independent bounded
implementation, not a scheduler copy.

`make test-event-cancel test-event-timed test-event-immediate test-event-flags`.
External observer: `make build/inspect_public_event_cancel`, then
`python3 tools/verify_public_event_cancel.py build/cellseed ELF EXPECTED`.
Pinned test genuinely calls cancel twice (#116164 and #123034, both
invalid ID 0, count null) and returns ESRCH. It then progresses to the
first actual thread-create import sysPrxForUser:0x24a1ea07, PC 0x1ff0028,
retired 175295. Actual output 1863/2790 bytes matches exact expected prefix
(previous 1214). Two live flags, zero successful cancel calls, zero woken.
No guest exit. No external ELF or expected bytes packaged.
