# Explicit bounded private mmapper search-and-map (0.83 experiment)

Primary ABI evidence: pinned [PSL1GHT sys/memory.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/memory.h) declares raw syscall 337, signed result, reservation address, memory ID, flags, and a 32-bit output pointer; its RW flag is 0x40000. The [runtime sbrk implementation](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librt/sbrk.c) reserves the VA range, creates a physical object, then requests search-and-map before appending the region. The [RPCS3 primary implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_mmapper.cpp) validates reservation, area and object, finds an aligned VA, maps the existing backing, and publishes the selected address.

The explicit pre-start enable_mmapper_search_map() extends the physical-object profile by exactly one mapping. The previous reservation base 0x20000000, size 256MiB and 1MiB physical object ID 0x08000001 must exist. Only actual RW flag 0x40000 and an aligned validated stack output pointer are accepted. One existing zeroed backing becomes accessible to CPU data operations at [0x20000000,0x20100000); the rest of the reservation is still a hole. Mapping does not allocate or charge physical quota twice. No executable mapping, HLE buffer permission, HLE output permission, cross-Memory DMA, RSX IO, alias, remap, unmap, free or additional object support is added. Process exit closes this mapping before releasing the backing. Older profile remains unchanged and still stops at raw 337.

Pinned unchanged public rsxtimestamp plaintext ELF SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4: actual raw337 completes and writes 0x20000000 at 0xd0100a40; quota remains 31MiB from 32MiB. Actual guest subsequently modifies the new backing and progresses to 3,936 retired instructions and 32 imports, next stop memory-fault at sysPrxForUser:0x2f85c0ef (sys_lwmutex_create), PC 0x1ff0e88, destination 0x200000e0. The destination is CPU-mapped, but not admitted to this HLE handler. No GCM context, accepted publication, game, frame, FPS or successful process exit is claimed.

Tests validate complete 1MiB backing as scalar 8-byte chunks, page endpoints of the remaining hole, invalid args, old profile, duplicates, foreign CPU/memory, quota preservation, no cross-Memory DMA, no HLE permissions, no execution, no RSX I/O, output and adjacent guards, and process-exit cleanup. The revised Release observer has 270,817 total assertions; the prior physical-object observer still passes 8,404 assertions and exact original 1,535-retired stop.

```
make test-public-psl1ght-mmapper-map PSL1GHT_ELF=/path/to/rsxtimestamp.elf
make test-public-psl1ght-mmapper-object PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

External ELF is hash-gated and not bundled.
