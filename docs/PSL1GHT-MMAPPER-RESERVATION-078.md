# Explicit virtual-only mmapper address reservation (0.78 experiment)

Pinned open-source PSL1GHT [sys/memory.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/memory.h)
defines syscall330 with size, flags, alignment and a 32-bit address output
plus signed return status. Its [sbrk constructor](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librt/sbrk.c)
requests 256MiB VA with 1MiB-page and all access-right flags, alignment0.
It uses separate memory allocation and search/map calls for physical
backing. The [RPCS3 primary mmapper source](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_mmapper.cpp)
also separates address reservation and physical-backed mapping, with
zero alignment handled as 256MiB alignment for this SDK pattern.

This independent narrow experiment requires
`enable_sparse_spinlock_initialize()` and then explicit pre-start
`enable_mmapper_address_reservation()`. Only the actual observed raw330
call shape (size=0x10000000, flags=0x40f, alignment=0) from the single
admitted CPU is accepted, with aligned 32-bit output in writable sparse
image data. One selected aligned **virtual-only** interval
[0x20000000, 0x30000000) is recorded in process metadata after complete
validation and its base returned to the guest with CELL_OK. The chosen
base is a deterministic harness placement, not a physical PS3 address
claim. The region is disjoint from the sparse image, flat RAM, existing
user heap (starts 0x30000000), SPU LS, stack and RSX ranges; page probes
refuse any pre-existing mapping. No allocation of 256MiB, no physical
page commitment, memory access, executable mapping, DMA/IO mapping,
shared-memory object, mapping or free syscall is implied. Other raw
mmapper calls remain unsupported. Repeat/foreign/invalid requests refuse
atomically. Existing actual process-exit transition clears reservation
metadata; no new success path for unresolved exit syscalls.

Owned tests exercise all 8,192 page endpoints across the entire reserved
range, CPU read/write/fetch and inter-Memory copy refusal, RSX IO map
rejection with an existing valid heap IO map independently preserved,
unchanged physical-memory quota, next heap allocation past its exact
boundary, default/refusal and 18 malformed argument cases, second
reservation, foreign context and actual owned process exit cleanup.

Pinned external official rsxtimestamp plaintext finalized ELF (SHA256
`a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`)
now reaches raw330 naturally at retired86, returns reserved base through
its real output word0x10051248; no backing. It then genuinely initializes
a second high-RW spinlock and stops at the unsupported sysSpinlockLock
import (NID0xa285139d) at PC0x1ff11b8, retired282/3 imports, actual r3
0x10051250 word0. Two genuine initialization calls; no lock acquired,
GCM context/publication0. No commercial game, successful guest exit,
physical render or FPS claim.

Commands:

```
make test-mmapper-reservation
make test-public-psl1ght-mmapper-reserve PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

The optional unchanged original ELF is SHA-gated and never included.
