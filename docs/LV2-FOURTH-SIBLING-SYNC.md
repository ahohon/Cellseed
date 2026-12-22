# Opt-in bounded six-context LV2 synchronization
The default launch and every earlier pair/nested/sibling profile retain their limits. The new
`--lv2-cell-page-thread-fourth-sibling-sync FILE [budget]` profile admits a main PPU, one master
and up to four of its joinable 4 KiB child PPUs. Each accepted child executes its actual entry
descriptor with its own stack, TLS and guard regions and parent-owned target-specific join.
It does not create host threads or represent a general PS3 scheduler.

This profile permits several unsatisfied event-flag waits on one MULTIPLE object; SINGLE still
rejects a second unsatisfied wait. Each admitted waiter retains its guest context, mask, mode,
result address and virtual deadline. Set stages the pattern in FIFO arrival order or numeric
priority order (lower number first, stable arrival ties), snapshots each satisfied waiter's
pre-clear result and applies its clear mode before inspecting the next. Set/cancel validates
all waking contexts before committing any result, pattern or statistics. Cancel publishes
the extant pattern, ECANCELED and actual count; destroy with queued waiters remains busy.
Aliased pending result addresses and cancel-count overlap are explicitly refused. When the main
PPU's unknown priority would affect ordering with another pending waiter on a priority object,
the profile stops rather than invents a priority. The bounded wait queue is one pending wait
per context, with no arbitrary guest thread admission. Earlier virtual timeout and timer-sleep
behavior remains unchanged.

ABI/reference evidence (read as technical reference, implementation authored independently):
RPCS3 `rpcs3/Emu/Cell/lv2/sys_event_flag.cpp` and `sys_sync.h` (FIFO/priority selection,
pre-clear snapshots, set/cancel and SINGLE/MULTIPLE semantics).
The owned fixture exercises actual guest queue arrival, two CLEAR waiters in reversed FIFO/
priority order, four simultaneous wakes, four cancellations, SINGLE rejection, result/count
alias refusal, actual child TLS/stack separation and four target-specific joins. Atomic rollback
tests perturb the saved input of the real last waiting main PPU in the direct observer and
verify the earlier valid waiters and object state remain untouched.

Pinned public `RPCS3/ps3autotests` event flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled. Actual 176,612 retired instructions
(175,326 main; 1,077 master; 79/46/46/38 siblings) reach the following genuine create request
(arg 4, priority 1504, 4096 bytes, flags 1), which is refused by the fixed capacity.
The fourth sibling's genuine arg 3/priority 1503 is accepted. Two flag waits and one one-second
sleep remain pending; virtual time is still 1 microsecond. No join or exit has occurred.
Verification compares actual TTY bytes against the exact first 1,881 of 2,790 reference bytes;
no new TTY bytes or completed original run are claimed.
