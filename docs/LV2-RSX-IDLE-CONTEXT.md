# RSX idle context resource (0.24 experimental profile)

The new opt-in `--lv2-rsx-idle-context` mode extends the isolated resource
profile from 0.23. It allocates a real **guest-backed idle context**, with
bounded data regions and local event queue storage. It is not a GPU
renderer, PS3 interrupt source, or implementation of `_cellGcmInitBody`.
Ordinary LV2 and `--lv2-rsx-resources` preserve their previous syscall
boundaries. No user/retail ELF is claimed to initialize graphics here.

## Admitted resource operations

* Raw 670 (`sys_rsx_context_allocate`): four distinct non-overlapping
  outputs in guest memory: BE-u32 context id, three BE-u64 mapped addresses.
  The live resource token from 668 is required; the supported main-memory
  system modes are exactly 0 and 0x200. A missing VRAM resource returns
  CELL_EINVAL; other modes, a wrong token, or additional live contexts are
  explicit model boundaries. All four pointer extents, alignments, and
  output aliasing are checked before committing memory. Context backing
  allocation failure returns CELL_ENOMEM without changing outputs.
* The context is a separate, zero-initialized, NX, contiguous 3 MiB mapping
  at model-chosen address `0x60100000`. It does not alias the 1 MiB device
  aperture, VRAM, user heap, or stack. It consists of raw DMA at +0,
  driver metadata at +1 MiB and reports at +2 MiB.
* Raw DMA PUT/GET/REF offsets are 0x40/0x44/0x48, initially all zero. Raw
  allocation is distinct from the default GCM FIFO initialization, which
  uses later offset/reset/segment setup and a different reference sentinel.
* Driver metadata known field offsets: versions 0/4, local-memory size 8,
  channel 0xc, core and memory clock declarations 0x10/0x14, notify,
  semaphore and report offsets 0x2c/0x30/0x34, system flags 0x50, handlers
  0x12c0, handler queue id 0x12d0. In the reference header, the comment
  next to systemModeFlags says 0x54; counting actual BE-u32 fields yields
  0x50, and the next array starts at 0x54 and ends at 0x10b8; this also
  agrees with the subsequent head and struct size. Using 0x54 for the
  field would break that layout.
* Report storage: 1024 BE-u32 semaphores (0x0000–0x0fff), 64 sixteen-byte
  notify records (0x1000–0x13ff), and 2048 sixteen-byte report records
  (0x1400–0x93ff). Timestamps begin with all bits set; notify payload and
  report values are zero, report pad is all bits set. The semaphore
  pattern and numeric version/channel/frequency values come from the
  cited emulator's reference initialization, **not a hardware measurement
  or a claimed firmware-guaranteed value**. They are model configuration
  data, not performance or host GPU specifications.
* A context includes a local event port and a connected bounded PPU queue
  (32 possible events, four BE-u64 fields each). Raw 131
  (`sys_event_queue_tryreceive`) reads that actual queue, with a checked
  count output and declared output buffer. While the idle context has no
  producer, count is zero and no event record is written. No invented
  interrupts, vblank, flips, timestamps, or completion events are sent.
  Blocking receive and event producer syscalls are unsupported. Negative
  or oversized receive counts are model boundaries; a nonexistent queue
  returns CELL_ESRCH.
* Raw 671 releases the idle context, its queue and port state and all
  3 MiB data; invalid/stale context id returns CELL_EINVAL. A live context
  pins the local memory resource: raw 669 is rejected until context free.
  IDs start from the conventional reference families and are never reused
  within a process. Context output addresses are ordinary guest addresses,
  not host pointers. Process exit releases all resources.
* The interpreter steps one instruction at a time only while this
  experimental context is live. A guest changing raw PUT, GET, REF,
  handler flags/queue id, driver-memory size or driver-system flags is
  stopped immediately with model-limit, including an exact budget
  boundary. No deferred FIFO job is silently accepted. Nonzero guest
  sleeps and externally advancing this context's virtual time are also
  rejected: no fake vblank or interrupt progress. Command memory cannot
  be mapped yet (raw 672/673/674 stay explicitly unsupported).

## Sources (checked 2026-12-22)

- [RPCS3 raw syscall numbers](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp)
  and [raw context allocate/free implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_rsx.cpp):
  these establish output widths, backed area size, resource relationships,
  queue capacity and the reference initialization data.
- [RPCS3 RSX structure layouts](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_rsx.h)
  and [PSL1GHT public GCM context/control ABI](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/gcm_sys.h):
  raw DMA control is separate from the high-level command context.
- [RPCS3 event queue/port ABI](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event.h)
  and [queue receive implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event.cpp):
  queue ids are opaque; each event consists of four 64-bit fields, and
  tryreceive writes only existing events and the count.
- [RPCS3 GCM initialization](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp)
  and [PSL1GHT rsxInit ABI](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/rsx.h):
  full initialization still needs SDK-dependent VRAM sizing, offset
  tables and IO mapping, command-segment begin/end/current/callback,
  default FIFO reset, display/tile/zcull state, GPU execution and a
  guest interrupt-thread lifecycle. No SDK or emulator implementation
  copied, and no commercial data used.

## Reproduce

```sh
make -j4 all test-rsx-idle-context test-rsx-resources
python3 tools/make_rsx_idle_context_fixture.py build/rsx-idle-context.elf
build/cellseed --lv2-rsx-idle-context build/rsx-idle-context.elf
```

The self-checking original PPC64 ELF allocates VRAM, creates raw context,
reads DMA/driver/report fields, gets an actual empty context event queue,
then releases context and VRAM and exits. Negative fixtures try to publish
a command, sleep, free live VRAM or read freed DMA; these stop explicitly.
The older resource profile still stops on 670. C++ tests independently
verify every semaphore, notify and report record, all output aliases
and lifetimes, NX and bounds, initial metadata, queue isolation and
exact-budget publication detection. No rendered frame or gameplay FPS.
