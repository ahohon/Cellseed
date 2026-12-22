# Opt-in production PPU thread pair

`cellseed --lv2-cell-page-thread-pair FILE [budget]` uses the real compact
ELF loader, PRX binder, PPU interpreter, Memory mappings and Lv2Process
entry point. The process admits exactly its original main CPU/address space
and a single child context; that child must use a supported joinable
`sysPrxForUser:0x24a1ea07` request, 4096-byte stack, priority 1500, and a
validated file-backed executable compact entry descriptor and bounded
readable name. The chosen IDs are per-process logical guest values, not host
thread IDs. The main and worker execute one instruction each in alternating
order while runnable. No host thread, wall clock, or fabricated scheduling
interrupt is introduced. This is a deliberately bounded model, not the
general PS3 priority scheduler.

The main TLS import `sysPrxForUser:0x744680a2` actually initializes main
TLS. The worker's separate TLS is allocated from an immutable snapshot of the
loader-validated template (up to 4 KiB total), with zeroed BSS and system
area. Both contexts use the real identity import; the child's descriptor,
argument, stack and TLS base are independent. The scheduler only permits
raw 41 from the worker and raw 44/3 from main. A join with a running child
blocks the main context; only an actual raw child exit and valid output
address cause join publication and removal of worker stack/TLS. Neither
instruction budget exhaustion nor worker trap/fault publishes a successful
join. The main must reap the child before process exit. This opt-in profile
does not combine with event flags, RAMFS, large TTY, RSX, or locks, and
refuses unimplemented raw syscalls/imports. The default CLI is unchanged.

Owned generated ELF test: both main/worker execute actual TLS and identity
assertions, shared write, and real raw exit/join (expected 203 retired; 117
main, 86 worker; one create, one blocked join, one exit, one join, two IDs).
CLI and direct-memory tests cover dirty output preservation, worker-fault
and unsupported syscall, malformed TLS, invalid join pointer, detached and
bad descriptor, guards/NX, budget fragmentation, alternate CPU refusal and
legacy profile still refusing creation. Source is generated locally by
`tools/make_lv2_thread_pair_fixture.py`; no external binary required.
`make test-lv2-thread-pair` runs the tests.

The isolated 0.45 TLS observer remains separate and unchanged. General
event flag queues, ownership-aware locks, multiple children, detached
threads, full TCB allocation, and real PS3 scheduling semantics remain out
of scope. The original public event-flag test's last validated exact
output was 1863/2790 bytes; this profile does not claim progress on that
external program.
