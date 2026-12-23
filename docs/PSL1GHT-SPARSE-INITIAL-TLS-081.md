# Explicit loader-established initial local-exec TLS (0.81 experiment)

This is a distinct, bounded host startup profile, not a claim that the
physical PS3 kernel or every SDK initializes TLS at this exact time
or guest address. The old import-initialized TLS path and its default
refusals are unchanged. The new profile does not invent an import or
a guest instruction.

Primary ABI evidence:

- [ELF gABI PT_TLS](https://gabi.xinuos.com/elf/08-pheader.html#thread-local-storage)
  specifies initialized template bytes, total TLS extent and alignment.
- [PPC64 ELF ABI 1.7](https://refspecs.linuxfoundation.org/ELF/ppc64/PPC-elf64abi-1.7.html)
  establishes r13 for TP-relative TLS addressing. The
  [OpenPOWER ABI specification](https://openpowerfoundation.org/specifications/64bitelfabi/)
  defines the 0x7000 TP displacement. The primary
  [RPCS3 TLS implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_ppu_thread_.cpp)
  independently uses a 0x30-byte system area, copies initialized
  bytes and zeroes the rest, then puts start-of-data+0x7000 in r13.
- Pinned PSL1GHT [crt0.S](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/crt/crt0.S)
  and [crt1.c](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/crt/crt1.c)
  show this modern CRT runs constructors without an explicit TLS
  initialize call. The actual original ELF executes an instruction
  using r13-0x7000; with r13 unset it genuinely faults at PC0x25bc8.

On a successful validated compact sparse ELF load, private Memory
metadata records the exact source template, lengths and alignment.
The separate explicit pre-entry `prepare_sparse_main_tls` API
requires the previously admitted single-CPU sparse startup profile,
correct entry/TOC and mapped stack, r13 initially zero, no prior run
or initialized TLS, and the original validated template metadata.
The fixed pre-existing reserved CellTls slot is checked for bounds,
nonoverlapping readable/writable ELF ranges and alignment (positive
power of two, <=4096). Only the 0x30-byte immediately preceding
system area and exact TLS extent are written: copy the initialized
bytes and clear the remaining extent. For a pure NOBITS template
no source byte is read. Then mark readiness and set r13 to the
data start plus 0x7000. Existing flat RAM size and user quota do
not increase. No new HLE output permission, dynamic TLS, worker
or import ABI is implied. Only this profile prohibits instruction
fetch and cross-Memory transfer intersecting the reserved TLS slot;
legacy flat accesses outside this explicit change remain unchanged.

Pinned finalized public rsxtimestamp ELF (external SHA256
`a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`):
original template VA0x565b0, filesz0, memsz0x780, align8; chosen
TLS data0x1fd1000, TP0x1fd8000. Original guest performs genuine
newlib lazy reent initialization, existing lwmutex calls and
two spinlock acquisitions/one release. It reaches 1,519 retired /
11 imports, next unsupported sysMMapperAllocateMemory import
NID0xb257540b (pinned SDK exports), PC0x1ff0ed8, requested size
1MiB/flags0x400, output pointer0xd0100a44. Virtual reservation
remains unbacked; allocation not implemented; no frame/GCM,
game, FPS or successful guest exit.

```
make test-public-psl1ght-initial-tls PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

All external inputs hash-gated and not included. Direct tests
validate every system/TLS byte, exact copy and zero tail using
a separate diagnostic observer-file mutation (never executed
as the original), boundary sentinels, NX/DMA refusals, preserved
GPRs/HLE permissions, malformed/foreign/no-profile/post-start
and repeat refusal. The old actual 0.80 TLS fault is preserved
by its own regression with no pre-entry API.
