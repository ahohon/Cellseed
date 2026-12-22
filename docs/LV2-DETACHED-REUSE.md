# Opt-in one detached generation slot after the actual master join
New `--lv2-cell-page-thread-detached-reuse FILE [budget]` extends the zombie-master profile.
Old launch profiles preserve all admission and lifecycle boundaries.

Primary ABI: RPCS3's
[sys_ppu_thread.h](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_ppu_thread.h)
defines the joinable flag as 1; the actual public test creates detached threads with flags 0.
[sys_ppu_thread.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_ppu_thread.cpp)
distinguishes joinable zombie exit from detached termination/ID cleanup and rejects joining a
detached identity. [sys_ppu_thread_.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_ppu_thread_.cpp)
releases wrapper TLS before the kernel exit. This bounded implementation admits only
main-created, priority-1500, flags-0, 4 KiB detached requests **after the original master
was genuinely joined**; a single physically reaped master slot can be reused at a time,
up to four sequential detached generations. Each successful reuse gets a fresh monotonic
logical ID beginning at 0x1000008, and a new pristine guest TLS image and guarded stack.
No currently live slot or old zombie mapping may be overwritten. Creator identity, not
physical slot number, controls join authorization; a new detached occupant is not the
parent of old master-created zombie IDs.

A detached child cannot join or create other workers in this subset, and cannot be joined.
A raw41 request by a detached child is explicitly refused because it is not the user-mode
TLS-release wrapper. The supported actual wrapper validates the child's identity, pending
outputs and mutex/descendant state, then releases its own TLS and stack immediately, records
actual exit and detached reap (not a join), and stops executing that guest thread. Actual
main orphan joins and process teardown remain available only under the previous validated
conditions. No process cleanup occurs while a new detached context is still live.

Owned fixtures demonstrate two and four consecutive detached generations with their
actual fresh ID/priority/TLS, actual raw142 sleep completion only after genuine child exit,
stale master and first-generation IDs rejected, live detached join and old zombie join
from the reused slot refused, child-create/wrong-flag/raw-exit/invalid-TLS negatives,
live concurrency and lifetime limits, actual orphan join by main while the detached child
is active, and actual process teardown after detached completion.

Pinned public `RPCS3/ps3autotests` event-flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled.
Actual 241917 retired instructions (213315 main, 27532 master-slot, five original siblings
214 each). The first genuine detached create (caller 1, arg 0, priority 1500, stack 4096,
flags 0) succeeds, writes fresh ID 0x1000008 to actual guest output 0xd0100d60, and retires
53 detached guest instructions. Five original zombie stacks/IDs remain intact and their TLS
remains absent. The second actual detached request is refused because the single slot is
still live, with the original output identity unchanged. No detached exit or process reap
occurred in this public run. Exact 2535/2790 reference TTY bytes, no new TTY bytes versus
the zombie profile, no fabricated wake, exit, identity or join.
