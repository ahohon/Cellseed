# Dormant all-thread user event port reference (opt-in)

The `Lv2Process::enable_spu_common_event_port_reference()` gate is separate from
individual user-event links and disabled by default. Raw 251 takes a group ID,
queue ID, 64-bit eligible-port mask and one-byte guest result pointer. Raw 252
takes a group ID and port number. A fully initialized, owned, ordinary dormant
group of one to six members may connect to an owned PPU event queue using the
lowest requested port free on *every* member (bits 0 through 63). The result is
written only to the prevalidated caller-owned main-stack byte. Raw 252 clears
every member link for the selected port, regardless of the owning queue;
independent raw 191/192 links are the same records, not duplicate attachments.
An already-empty port is idempotently detached. Queue reference counts are per
member link, including different queues at the same port. A group can still be
destroyed under existing dormant cleanup semantics, which releases all links.

This scope does not admit a partial/running group, foreign object, raw or SPU
queue, mapped output, new host resource, event delivery, wake, exception route,
SPURS instance, or new scheduler state. Unsupported/invalid operations stop at
the existing model-limit boundary without modifying member links, queue counts
or output. The strict gate-off path remains an unhandled syscall. This is a
bounded reference implementation, not hardware-verified error/status behavior.

Public ABI/source evidence (no code copied):

- [PSL1GHT pinned header, raw 251/252 wrapper and argument widths](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/spu.h#L934-L943).
- [Independent RPCS3 implementation, common free-port selection and all-member disconnect](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_spu.cpp#L2206-L2313). Evidence for reference behavior only, not a physical PS3 calibration.

Optional verification:

```
make -j2 test-public-psl1ght-spu-common-event-port SPUTHREAD_ELF=/path/to/finalized/sputhread.elf
```

The test uses the pinned external open sample's ordinary startup until the
first user-port syscall, then deliberately invokes the new syscalls using that
guest `sc` instruction and creates additional real dormant group members in a
controlled harness. It is not a claim that the original sample invoked raw
251/252. The fixture's SHA-256 is validated by the Makefile and no ELF is
included. Cases cover all ports on group sizes 1..6 (384 live links), shared
masks and late occupied-member selection, mixed queues, per-member detach,
missing/partial groups, invalid pointers and IDs, queue destruction, group
cleanup and exit, guard bytes, queue emptiness and exact staged LS/PC/GPR.

The original open `spurs.elf` remains unsupported at `spursInitializeWithAttribute`
(NID aa6269a8); no SPURS kernel, worker, handler or instance is invented here.
