# Owned local PPU event ports

Opt-in single-main process profile for raw syscall 134 (create),
135 (destroy), 136 (connect local), 137 (disconnect), and 138 (send).
The pinned MIT PSL1GHT [event_queue.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/event_queue.h)
defines the local-port ABI and four 64-bit event words. Named ports
send their supplied source value; anonymous ports use the process ID
in the upper word and the port ID in the lower word. The pinned RPCS3
[event implementation](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_event.cpp)
independently documents the no-waiter FIFO path and full/disconnected/
already-connected errors. No code copied from the reference.

Eight local ports, each with a fresh process-private opaque ID and at
most one owned local PPU queue connection. A port creation output is
preflighted in the main stack. All local connections are counted
independently of SPU USER and group EXCEPTION links. The queue's existing
bounded storage receives the exact source and three payload words in
FIFO order; a full queue returns CELL_EBUSY without modifying storage.
Disconnect and port destruction retain already enqueued data.
The existing opt-in raw130 immediate receiver now also admits the local
port profile, returning four words in registers; its SDK wrapper is
responsible for copying them into the guest result structure.
Unknown canonical IDs report CELL_ESRCH; duplicate connection and
connected-port destruction report CELL_EISCONN; disconnected send
or disconnect report CELL_ENOTCONN. Noncanonical IDs, IPC/SPU queues,
unsafe spans and exhausted model registry remain explicit limits.

The previous strict queue-destruction profile is retained: a queue with
pending events or any live links is not destroyed. Process exit clears
the entire owned port/queue registry. Dormant SPU group destruction
releases only the relevant SPU USER/EXCEPTION links, leaving the local
port and real queue intact. No scheduler wake, blocking/timeout, IPC,
SPU receive, exception delivery, SPURS kernel or SPURS instance is
implemented here.

Optional test:
`make test-public-psl1ght-ppu-local-event-port SPUTHREAD_ELF=...`.
The fixture is pinned original open sputhread.elf. The test executes the
real public startup prefix, then uses controlled raw syscall replays,
not an unmodified application calling these new syscalls. Observed
53 cases and 400 exact FIFO receives, including all 10 full-queue
EBUSY scenarios, source/payload checks, stale ID and foreign-owner
refusals, guarded memory, port capacity and ID retirement, and actual
SPU group setup/destruction sharing a queue with all three link kinds.
This is generic event transport evidence, not an actual game or SPURS
execution claim.

## Optional owned batch receive

The separately enabled pre-entry `enable_owned_event_tryreceive_reference()`
requires the owned queue profile. Raw 131 is an immediate nonblocking
batch operation for a PPU queue with no waiters. The pinned RPCS3
[event ABI/reference](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_event.cpp)
establishes the four arguments: queue ID, event-array address, requested
count and actual-count pointer. Its [SPURS event-helper reference](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/Modules/cellSpurs.cpp)
uses this interface to collect up to seven further queued events in its
exception handling branch; no SPURS event helper or exception producer is
implemented here.

This scope bounds the requested count to 0..127 and requires the entire
requested array and the independent four-byte actual-count result to be
writable aligned active main-stack spans, nonoverlapping when the array
is nonempty. Zero requested count requires only the count pointer. A
nonempty queue returns up to its available events, in FIFO order, written
as four BE64 words per event. Only the returned event bytes and count are
modified; the queue compacts its remaining records and zeroes retired
slots. Empty queue returns count zero without blocking. Stale/unknown
canonical queue ID returns ESRCH; a live non-PPU queue returns EINVAL.
Malformed pointers/count/IDs, inconsistent queue/link metadata and waiters
remain model-limit stops before any data mutation. No wakeup, callback,
SPU receive, or exception delivery is inferred. The separate idle RSX queue
ABI remains unchanged; the dedicated owned queue ID range is disjoint.

The existing optional raw-call harness tests positive batch counts and
zero-count requests, full queues, empty/partial batches, two independent
queues, both protocols and representative capacities through 127. It also
tests stale IDs, SPU queue type, disabled gate, malformed size/address and
aliased results, and foreign CPU/memory refusal. A guarded output-array
oracle checks every byte, including unwritten slots and count, alongside the
existing independently modeled FIFO contents and link/reference counts.
A mixed-gate regression creates an actual idle RSX context and a separate
owned PPU queue in the controlled open startup harness. The real RSX queue
returns its zero pending count, the owned queue returns its independent
pending event using the 127-count profile, a stale owned ID continues to
resolve to ESRCH, and both actual resource owners are then destroyed.

## Optional quiescent cleanup

The separate pre-entry `enable_owned_event_queue_quiescent_cleanup_reference()`
requires the owned queue profile. The pinned PSL1GHT
[event queue ABI](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/event_queue.h)
identifies raw133 as removal of pending queue events. The pinned RPCS3
[event implementation](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_event.cpp)
and [mode constant](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_event.h)
identify forced destruction as raw129 mode1. The preceding linked SPURS
reference uses force in failed event-helper cleanup after disconnecting or
detaching its links; the broader waiter-cancellation path is outside this
model. No direct SPURS use of raw133 is claimed.

Drain admits only the owned PPU queue with consistent bounded storage and
no waiters. It clears pending event slots, leaves IDs, capacity, protocol,
local and SPU link metadata, all other queues and guest memory intact.
Its empty operation is idempotent. Force admits only a quiescent detached
owned PPU queue (zero waiters and every link class zero); destruction frees
that queue's actual host storage, whether empty or containing pending data.
It neither disconnects live links nor awakens or cancels threads. Normal
mode0 remains strict, including pending-data refusal; other force modes,
noncanonical IDs and SPU queues remain explicit model-limit boundaries.
Canonical stale IDs in the new paths report ESRCH. No ordinary or idle RSX
queue dispatch is changed.

The controlled open fixture exercises full queues (capacities 1, 7, 42,
127; both protocols), empty drains, retained live local/USER/EXCEPTION
connections, subsequent real sends and single receives, detached forced
retirement with pending data, ID reuse prevention, independent live queues,
all three link refusal cases, disabled gate, invalid mode/ID/type and
foreign CPU/memory refusal. No original SPURS worker, wakeup, initialization
or game execution is implied.
A mixed-gate regression also verifies that the genuine idle RSX queue is
not an owned drain/force target and remains live and readable separately.
