# Opt-in 32 MiB user arena and actual static1 GCM initialization (0.65)

Separate continuation of the [actual guest startup/trace 0.64](PUBLIC-STATIC1-GUEST-TRACE-064.md).
Default user arena remains exactly 4 MiB. No new ordinary CLI mode;
the optional authentic-static1 diagnostic can explicitly select a
bounded 32 MiB arena **before** guest startup/resource mapping.
This does not claim the physical PS3 total memory size or allocator
placement policy.

## Bounded memory semantics

The maximum reservation is 512 x 64KiB pages; active default 64 pages
and explicitly selected 512 pages. Allocation head length is now u16,
zero means free and UINT16_MAX means continuation. This distinguishes
288-page (18MiB), 512-page (32MiB) allocations and continuation markers
without narrowing/truncation. Existing first-fit 64KiB/1MiB alignment,
zero initialization/reuse, exact free-head checks, failed output
atomicity, process-local quota and NX data-backed permissions remain.
Allocation/size/IO bounds use the active profile; fixed non-overlap
assertions cover the maximum reserved range. An already allocated heap,
stack or RSX resources prevent enlargement. The selected capacity survives
teardown within that same harness process, with all allocation/mapping
state reset.

The reverse EA→IO map can represent all 32 aligned 1MiB heap slots,
initialized entirely to unmapped. Forward IO→EA remains the existing
256-slot map. All mappings require aligned live 1MiB-backed pages and
check both directions before changing either; exact idempotent repeats
remain admitted, conflicts atomic, unmap idempotent, live mapping pins
allocation, and high slots/teardown are independently checked. 64KiB
allocated spans must not become eligible RSX 1MiB backing merely by
happening to align or cover a large contiguous range.

## Original static1 unchanged guest result

The exact same pinned original public ELF as 0.64, SHA
`1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c`.
Default 4 MiB trace still reproduces 0.64's natural ENOMEM, guest
assertion and final unhandled 988. No forced return or guest edits.

With the explicit large arena:

- Natural raw syscall 348 at 0x1a97c before retired=2829 requests
  18MiB (0x1200000), alignment flag 0x400. At retired=2830 returns
  status 0 and its actual guest output pointer contains allocation
  base 0x30000000. No arbitrary success value is injected.
- Guest CRT memalign naturally yields 0x30100000. Authentic
  `_cellGcmInitBody` import at retired=3919 has output r3=0x30e00,
  command bytes r4=0x10000, IO bytes r5=0x1000000, IO address
  r6=0x30100000; returns 0 at3920. Original guest reaches real
  first GCM context in the existing capture-only model.
- Context 0x60000000, IO EA 0x30100000, begin=current 0x30101000,
  end 0x30107ffc; PUT=GET=0x1000. No publication accepted, no shim
  inserted, FIFO bytes=0. Total modeled user quota exactly 33554432,
  available14680064 (14MiB), matching the real 18MiB allocation.
- Earliest next natural stop: unhandled `cellGcmSys:0x51c9d62b`
  (level argument 2) at pc0x1ff0078, retired3944, 24 import calls,
  no TTY. Pinned [RPCS3 cellGcmSys source, named debug-level function](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L575-L589)
  describes a void level setter. This patch deliberately does not
  add that import or a fake success. No shader FIFO uploaded yet,
  no rendering or game/frame claim.

The optional observer repeats each unchanged guest run deterministically
and hashes input before/after. Output allocation EA read is read-only
from the actual guest syscall pointer, not inferred from desired address.

## Checks

Dedicated CPU memory test: 22,133 checks including default4MiB quota,
large 18+14MiB and 512-page head/tail markers, 64KiB/1MiB alignment and
fragmentation, direct raw allocation/quota syscalls, full/out-of-range
and malformed allocation failures preserving data and output pointers,
high forward/reverse IO associations, conflict atomicity, unmap/pin
and teardown, and 640 deterministic first-fit operations against an
independent occupancy interval model. Prior main-stack, CELL_LV2 loader,
LV2 and RSX mapped-FIFO tests maintain default behavior. Optional pinned
external test covers both unchanged default and successful explicit large
runs. No external ELF or source redistributed.

```sh
make test-large-user-arena
make test-public-static1-large-arena STATIC1_ELF=/path/to/rsx_fp_static_test1.ppu.elf
make test-main-stack test-cell-thread test-rsx-mapped-fifo test-lv2
```

All work is host CPU and capture-only GCM metadata; no actual RSX drawing
is claimed from this run. The next import remains an explicit stop.
