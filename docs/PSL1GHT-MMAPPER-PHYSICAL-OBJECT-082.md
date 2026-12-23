# Explicit bounded private mmapper physical object (0.82 experiment)

Primary ABI evidence: pinned open-source PSL1GHT
[lv2/memory.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/memory.h)
declares signed result, size, flags and a 32-bit memory-ID pointer;
[exports](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/liblv2/exports.h)
maps sysMMapperAllocateMemory to NID0xb257540b; the pinned
[sbrk implementation](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librt/sbrk.c)
first reserves VA space, allocates memory by ID, and separately
requests search-and-map. The [RPCS3 primary wrapper](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_mmapper_.cpp)
allocates a private memory object; [object implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_mmapper.cpp)
charges quota on ID creation and releases it on lifetime end, not
on a guest virtual address reservation. Its [object definition](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_mmapper.h)
uses ID class base0x08000000.

Explicit pre-start `enable_mmapper_memory_object()` is required.
The prior single-CPU sparse startup/TLS and virtual reservation
must be active. Only the exact observed 1MiB size, page-size flag
0x400 and aligned 32-bit output in the admitted stack are modeled.
Exactly one private 1MiB zeroed host backing is allocated and charged
to the same modeled user quota as ordinary heap allocations before
an opaque process-local handle0x08000001 and CELL_OK are committed.
The opaque token is a deterministic model value, not a physical
PS3 handle promise or a guest EA. No guest mapping is created:
the entire reserved region and the token remain inaccessible to PPU,
SPU DMA, RSX IO, or HLE. Ordinary heap allocation enforces shared
remaining physical quota; previous heap allocations and RSX IO
mapping remain unchanged. Actual existing process exit releases
the object and its quota. No mapping/free/import-from-container,
shared object, IPC, aliasing or multiple-object policy is fabricated.
Other requests, invalid bounds, quota exhaustion, duplicates and
foreign context explicitly refuse without guest memory or quota
mutation. Older profiles retain their exact prior stops.

Unchanged pinned public finalized rsxtimestamp plaintext ELF
(SHA256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`)
now actually invokes sysMMapperAllocateMemory and receives the
model handle in its aligned stack output0xd0100a44. Actual user
quota drops 32MiB to31MiB; no virtual mapping. The guest then
reaches syscall337 (sysMMapperSearchAndMap) at PC0x20e2c,
retired1,535 /11 imports, args base0x20000000, object0x08000001,
flags0x40000, out0xd0100a40. This actual map is still unsupported.
GCM context/publication0; no game, frame, FPS or successful process exit.

```
make test-public-psl1ght-mmapper-object PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

All external inputs hash-gated and never included. Direct tests
validate 8,192 inaccessible page endpoints, exact opaque backing,
quota coupling and heap refusal/restore, previous RSX IO mapping
preserved, DMA/IO rejection, output word and register preservation,
invalid/duplicate/foreign/default/prerequisite failures, genuine
owned process exit release, and still-unsupported map.
