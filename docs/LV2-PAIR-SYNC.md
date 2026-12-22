# Opt-in two-context event and lightweight mutex synchronization

`cellseed --lv2-cell-page-thread-pair-sync FILE [budget]` extends the
bounded 0.47 PPU pair event profile with actual lightweight mutex imports
for the admitted main and one 4 KiB joinable worker. Older pair, event and
legacy single-context profiles retain their previous behavior.

The process table retains each validated control address, guest queue ID,
attributes and bounded name. A create uses the existing checked control
block and per-process resource allocation. Lock/unlock/destroy validate
the address, queue ID, attributes, guest owner/depth/waiter words and
admitted contexts before mutation. The supported FIFO/priority and
recursive/nonrecursive attributes are the same bounded cases as the
legacy profile. There are only two admitted CPUs, thus at most one
contending waiter per owned mutex. Recursive ownership changes depth;
a recursive owner does not release a waiter until the last unlock.
Self-lock on a nonrecursive mutex returns EDEADLK; non-owner unlock
returns EPERM; destruction of an owned/queued mutex returns EBUSY.

A real contending lock retires its import trap and suspends the actual
context with a registered pending request. It increments the guest
waiter word and preserves the return register until completion. The
owner's final real unlock validates that saved request (PC, arguments,
control/queue identity, owner/waiter words), transfers the guest owner
word to the waiting CPU, clears the waiter word and returns success to
that CPU. The high-level import is atomic within this single-instruction
scheduler; no host mutex or transitional reservation is exposed to
another guest instruction. A finite virtual deadline removes the actual
waiter with ETIMEDOUT; the other owner/depth is untouched. Event and
mutex deadlines share the same earliest-deadline policy: no virtual time
is advanced while a CPU can run, and all simultaneously due outputs
must validate before any commit. An unbounded cross-lock deadlock stops
with both real owners/waiters intact.

No general inline contested atomics, priority scheduler, inheritance,
condition variable, recursive child creation, detached threads,
arbitrary additional imports or host process calls are promised.
Worker exit while owning a live lock or leaving a mutex in its private
stack/TLS is an explicit refusal, not an invented unlock or join.
Process exit requires the real child to have been reaped and live locks
to be free; remaining free process resources are reaped. The actual
uncontended guest words used by the prior profile remain visible.
An unknown/copied/forged control or mismatched queued state stops.

Only additional services observed on the pinned original startup are
admitted: checked memory quota query (raw 352), allocation (raw 348),
bounded shared guest TTY capture (raw 403), existing virtual clock import,
main's two validated exitspawn hook registrations, and raw 48 query of
the **actual admitted worker's requested priority** into its valid
signed 32-bit output. The latter is not a scheduling implementation and
does not invent a main priority. No imported process-exit callback
execution is provided. Allocation/quota and TTY capture share the
existing checked code with the legacy runtime; capture never writes a
host terminal or host file. Unknown syscall/import remains a stop.

ABI references: [RPCS3 public lwmutex declarations](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_lwmutex.h),
[public create/lock/unlock wrapper](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_lwmutex_.cpp),
[thread priority syscall implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_ppu_thread.cpp),
and [public syscall table](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp).
Independent bounded implementation, not a copy of the full scheduler.

## Actual tests

`make test-lv2-pair-mutex` generates 14 owned compact ELF cases with real
PRX imports, TLS, identity, stack and scheduler path. Handoff473 retired
includes EPERM, busy destroy, one actual queued wait/transfer and guest
exit0; recursive531 proves first release preserves waiter and depth;
nonrecursive505 proves EDEADLK; reverse420 transfers ownership worker
to main; timeout409, virtual5, removes only waiter. Two-lock deadlock392
preserves both controls; forged ID102, worker-held exit400 and main-held
exit194 refuse without fake lock release or exit. Reap442 closes only
free live object at process termination; mixed event/mutex deadline458
(virtual3) allows actual subsequent transfer, equal deadlines427 (virtual5)
timeout both. Worker priority495 and bad output214 verify actual requested
priority and refusal without output. Direct C++ observer verifies guest
memory/scheduling, sliced budgets, foreign context denial, tampered
pending wake and mixed simultaneous deadline rollback.

Unmodified pinned [public ps3autotests event-flag homebrew](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_event_flag):
`make test-public-pair-sync EVENT_FLAG_ELF=... EVENT_FLAG_EXPECTED=...`
pins both inputs, runs the normal CLI and independent full TTY observer.
Actual **1881/2790 bytes** match the reference, SHA256
f1ce03d031934c8a141872740118cc54bd3c6bee6656021a5f9ad0ecbc45d215.
This extends the earlier 1863-byte exact prefix by 18 bytes emitted by
the actual master worker. Total **176251 retired** (main175326, worker925),
one real create, one actual main blocked join, worker live, no reaped join,
no guest process exit. The next natural stop is the master's nested thread
create import sysPrxForUser:0x24a1ea07 at PC0x1ff0028, deliberately outside
the one-worker profile. The original source asks to create five further
workers; this is not a completed event-flag test or game launch.
No external ELF or expected bytes are bundled.
