# Opt-in one final joinable guest wave after four detached creations
New `--lv2-cell-page-thread-joinable-wave FILE [budget]` extends the four-detached-slot
profile with one additional guarded 4 KiB stack/TLS worker region reserved for a final
main-created joinable request. Previous profile limits, IDs and observed stops remain
unchanged. This is not arbitrary thread admission: only after the actual master join and
four genuine detached generations can main create one additional priority-1500, flags-1
joinable guest with fresh ID 0x100000c. It uses a truly reaped slot if one exists, otherwise
the newly admitted region. A second such request, earlier joinable request, or fifth
detached request is refused without publishing an ID.

Actual joinable wrapper completion releases its own TLS, keeps its stack/ID until its
real main join, and publishes the original 64-bit exit value only to the actual validated
joiner. The new logical ID and creator identity are independent of any previous slot
occupant, including reuse of the original master slot. Existing detached and original
zombie lifetimes remain unchanged. No arbitrary peer join, callback, timer or queue
behavior is added. Primary ABI underlying the bounded create flag, raw join and wrapper
cleanup is unchanged (RPCS3 sys_ppu_thread.h, sys_ppu_thread.cpp, sys_ppu_thread_.cpp).

Owned guest fixtures prove real final joinable create in a new slot and in the previously
reaped master slot, both blocked-before-exit and already-exited join orderings, actual
cancel of two genuine event-flag waits and real cancel count, actual guest sleeps,
strict admission boundaries, stale/foreign join rejection, invalid TLS and output refusal,
and observer-injected invalid saved main join with no partial result/TLS release.
Process teardown occurs only after actual guest request and completion of the new workers;
old zombie maps remain until then.

Pinned public `RPCS3/ps3autotests` event-flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled.
Actual 242804 retired instructions (213505 main, 27804 original master/reused first slot,
five original siblings 214 each, second detached 116, third 123, fourth 122,
new joinable 64). Genuine final joinable request (caller 1, id_out 0xd0100d60,
descriptor 0x20078, arg 0, priority 1500, stack 4096, flags 1, name 0x1c020)
is accepted. Fresh ID 0x100000c appears in guest output, main's actual join on that ID
is pending (result pointer 0xd0100d58). The actual cancel worker wakes both queued
flag waiters, then genuinely requests a one-second sleep (deadline 7000001 us, clock
still 6000001 us, pending). No flag waiters remain. The next actual guest stop is
sysPrxForUser:0x1573dc3f lwmutex_lock at PC 0x1ff0008, context 8: the bounded one-waiter
mutex refuses the third detached thread's lock request because the first detached ID
0x1000008 owns control 0x20920 and the second ID 0x1000009 is already queued.
All old zombie mappings remain intact, four detached workers and final joinable worker
remain live, no new joins/exits or process cleanup occurred. Exact 2535/2790 reference
TTY bytes; no extra output or fabricated wake is claimed.
