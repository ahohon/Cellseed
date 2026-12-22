# Opt-in two-context event flag queue

The real production CLI profile
`cellseed --lv2-cell-page-thread-pair-event-flags FILE [budget]` extends the
bounded 0.46 PPU pair with process-private event flags. The older pair and
single-context flag profiles remain independent and unchanged. The new
profile admits the same main and one 4 KiB joinable worker, and at most
one pending flag wait owned by each context. A waiting context cannot
retire instructions until its real wait is completed. Join blocking is
independent from event blocking.

Supported raw flag calls are create(82), destroy(83), wait(85), trywait(86),
set(87), clear(118), cancel(132), and get(139). The existing bounded
private object validation is used for common operations. Wait examines
the actual 64-bit flag pattern; AND/OR and CLEAR/CLEAR_ALL are handled.
An unsatisfied wait records the actual guest request and already-advanced
PC; the result pointer and return register remain unchanged until wake.
An unsatisfied trywait reports EBUSY, not a queued sleep.

A real set or cancel performed by the other runnable PPU can wake the
actual owner. Wake atomically validates the recorded resume PC, request
registers, worker identity and result address before publishing output
and releasing that owner's blocked state. Set publishes the satisfying
pattern before clear; unrelated bits do not wake. Cancel publishes the
current pattern and ECANCELED plus the actual waiter count; no fabricated
output when count is invalid. Destruction with an extant waiter returns
EBUSY; a second unsatisfied wait on a SINGLE object returns EPERM. An
ambiguous overlap of simultaneously pending outputs or cancel-count and
wait-result outputs is an explicit model limit rather than an invented
ordering. Guest memory is shared; waiter ownership is about scheduler
state, not protection of the owning thread's data from other guest code.

A finite timeout uses the deterministic virtual clock. Only when
there is no independently runnable context does the scheduler advance
to the earliest queued finite deadline (no host sleep, no fabricated
instruction time). It validates all simultaneously due outputs before
changing time or publishing a result. Actual result is the pattern at
that deadline and ETIMEDOUT; the clock cannot be injected from the
outside for this profile. A timeout of zero means unbounded wait.
With no runnable context and no finite deadline, stop explicitly at a
model limit; waiting state and dirty outputs remain unchanged. Budget
exhaustion likewise does not complete a wait. No priority order is
claimed for a multi-producer system: with these two admitted CPUs there
is at most one waiting context when the other context makes set/cancel.

ABI references: [RPCS3 public event flag declarations](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.h),
[public event flag implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.cpp)
and [error constants](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/ErrorCodes.h).
This is an independently implemented bounded deterministic model, not a
copy of the general production PS3 scheduler.

`make test-lv2-pair-flags` regenerates 15 owned compact ELF cases with the
actual TLS/identity/import/worker and join path. Successful cases include
actual worker wake after unrelated set (246 retired, result14, pattern12),
cancel after changing pattern (271 retired, waiter result8, cancel count1
then0), timeout after changing pattern (235 retired, virtual7 us, result12),
two pending waiters timeout+cancel (255 retired, virtual3 us), simultaneous
deadlines (245 retired, virtual7 us, both results4), reverse worker-to-main
set (201 retired), SINGLE second waiter refusal then real wake (262
retired), AND plus clear-all (232 retired), trywait and cleanup cases.
Negative cases include infinite deadlock (194 retired, no exit),
faulted producer (159, no wake), invalid result/count pointers,
output alias refusal, budget slicing/zero-budget and corrupted pending
argument refusal before any set mutation. Direct C++ observer verifies
actual guest memory and contexts; no hard-coded output injected in CLI.

This does not yet admit the original program's other prior imports, TTY,
general timed sleeps, locks, multiple children, or asynchronous events in
the same process. No progress is claimed beyond the old original event
flag ELF's previously verified 1863/2790-byte exact prefix. No original
ELF or hardware results are bundled.
