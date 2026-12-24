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
