# Explicit high sparse spinlock initialization (0.77 experiment)

The pinned open-source [PSL1GHT header](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/spinlock.h)
and [exports](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/liblv2/exports.h)
declare a 32-bit pointer and void result for sysSpinlockInitialize
(NID 0x8c2bb498); the [RPCS3 primary source](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_spinlock.cpp)
also describes initializing the big-endian spinlock word to zero.
This is a narrow independent implementation, not a copied code path.

Explicit pre-start `enable_sparse_spinlock_initialize()` is required,
and can only run on the sole admitted CPU in that address space. It
admits naturally aligned four-byte writable *sparse* image words.
Exactly four bytes are set to zero with no fabricated return status;
neighbouring memory and other GPRs are unchanged. No heap/flat/stack/RO
substitution or worker thread, no guest spinlock lock/trylock/unlock
handling, no contention or timer behavior, and no new guest error ABI.
The harness cap is 64 successful initializations; invalid addresses,
foreign context and cap exhaustion refuse explicitly and atomically.

The same externally supplied, SHA256-pinned finalized public
rsxtimestamp ELF from 0.76 now naturally executes one real init and then
reaches syscall 330 (0x14a) after 87 guest instructions, PC0x20be4,
arguments r3=0x10000000, r4=0x40f, r5=0, r6=0x10051248. This is
sys_mmapper_allocate_address in the SDK; it remains unsupported.
No GCM context or publication, game, successful process exit or frame.
The old profile remains unsupported at the first init.

Run the optional authentic proof with an unchanged external ELF:

```
make test-public-psl1ght-spinlock-init PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

All external inputs are hash-gated and not included. Direct tests
validate exact selected-word initialization, preserved registers and
neighbors, default refusal, ten invalid pointers including low and
RO ranges, cap, foreign CPU and memory, wrong module and untouched
spinlock siblings. The genuine untouched caller subsequently reaches the
next syscall naturally, not by modifying an executable or fabricating
dispatch results.
