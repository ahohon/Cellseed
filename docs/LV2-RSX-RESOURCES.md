# LV2: RSX memory resources (0.23)

Precondition for default GCM initialization, **not an implementation of
`_cellGcmInitBody`**. The isolated `--lv2-rsx-resources` option admits three
raw guest system calls in one process. It leaves them unsupported in the
normal LV2/homebrew profiles. The other RSX syscalls (including context
creation) and the original `cellGcmSys` import remain explicit stops.

* 675 (`sys_rsx_device_map`): accepts device id 8 and an aligned, completely
  writable BE-u64 output. The second pointer is ignored. The guest receives
  a stable, model-chosen address 0x60000000 for a 1 MiB backed data-only
  aperture. Re-mapping preserves data. This aperture is ordinary guest
  memory in this profile, with no MMIO register behavior or GPU device.
* 668 (`sys_rsx_memory_allocate`): accepts an explicitly supported default
  signature (flags, a5, a6, a7 = 8, 0x300000, 16, 8), non-zero sizes
  divisible by 1 MiB and at most 256 MiB. Both output ranges (BE-u32 handle
  and BE-u64 address) are validated, including non-overlap, before allocating
  or writing either one. Allocates actual zeroed CPU-backed guest-local
  memory at 0xc0000000, separate from user heap and device aperture; neither
  addresses nor handles represent host pointers. A second simultaneous
  allocation returns signed CELL_ENOMEM without changing output words or
  existing resource data. Allocation failure likewise has no partial
  commit. No GPU/Vulkan resource has been allocated.
* 669 (`sys_rsx_memory_free`): one exact current opaque token. Free
  invalidates the region; a read using the stale address faults. Each
  subsequent allocation gets a fresh token and zeroed storage. Wrong/stale
  token, zero-size query, unsupported flags or sizes are explicit model
  limits rather than guessed status codes. The device aperture has no
  independently implemented unmap yet; both resources are released on
  guest exit or when the Memory owner ends.
* All regions are NX, bounded guest memory, available to checked data
  transfers, with no shared backing across processes. This never changes
  the 4 MiB user-heap accounting or stack guard. No external callbacks,
  threads, host files or real device access.

## Sources and scope

The independent model follows the documented parameters and observable
widths in [RPCS3: raw syscall table 668–676](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp)
and [RPCS3: sys_rsx.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_rsx.cpp)
(checked 2026-12-22). The implementation's local-memory base, allocation
granularity, upper limit, default argument example and id-8 map size
provide evidence for this bounded subset; the source itself marks the
zero-size query and unmap as unfinished. The fresh-handle policy and exact
device address are Cellseed model choices, not platform ABI promises.
No SDK or emulator source copied; no external ELF distributed.

An actual GCM init still requires context creation (raw 670) including
driver/report state, event queue/port and interrupts, IO mappings and
consumption of the default segmented FIFO, among other services.
The original graphics ELF reaching the GCM import cannot proceed yet.

## Build and test

```sh
make -j4 all test-rsx-resources
python3 tools/make_rsx_resources_fixture.py build/rsx-resources.elf
build/cellseed --lv2-rsx-resources build/rsx-resources.elf
```

The self-checking original PPC64 ELF calls 675 twice; checks the returned
mapping and ignored output; allocates VRAM, writes the first and last
words, frees, re-allocates fresh storage, and exits via syscall 3.
Other versions deliberately attempt an out-of-range load, stale load,
or repeated free, and fail as expected. Ordinary LV2 without opt-in
still rejects syscall 675. C++ checks cover maximum-size allocation,
mapping boundaries, non-executable mappings, strict output transaction,
guest isolation, unknown parameters, stale tokens, process exit and
the explicit context-allocation stop.
