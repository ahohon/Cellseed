# Explicit matching single-owner sparse spinlock release (0.80)

The pinned open-source [PSL1GHT header](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/spinlock.h)
and [exports](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/liblv2/exports.h)
declare void sysSpinlockUnlock(s32*) and NID0x5267cb35. The
[RPCS3 primary source](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_spinlock.cpp)
writes a zero release word; this profile implements a narrower
single-owner subset, validating exact prior model state first.

Separate pre-start opt-in `enable_sparse_spinlock_unlock()` requires
the previous explicit init, VA reservation and uncontended lock
profiles. Only the sole admitted CPU and aligned high-RW words
initialized and owned by this profile with the exact reference held
word 0xabadcafe can release. Exactly four bytes are set to zero,
owned metadata becomes false, and GPRs are preserved for void ABI.
Cap64 successful releases; old profiles remain unchanged. Unknown,
unowned, forged held word, reset/changed owned word, foreign context
and unaligned/inaccessible pointers refuse atomically. No contention,
other CPU synchronization, wait, trylock or fake success/error
codes. The marker is a bounded reference-model value, not a physical
PS3 claim.

Unchanged pinned plaintext official rsxtimestamp ELF (external,
SHA256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`)
now performs two actual initializations, one real virtual-only raw330
reservation, one actual acquire and matching release. At 538
retired/4 imports the next natural stop is an actual memory fault
PC0x25bc8 instruction0xebe90000 (ld r31,0(r9)). The preceding actual
addi sets r9 from r13-0x7000, but r13 is zero; effective address
0xffffffffffff9000 is unmapped. No TLS startup ABI is fabricated
here. Previous explicit import-initialized TLS profile remains
unchanged. GCM context/publication0; no game, frame, FPS or successful
guest exit claim.

```
make test-public-psl1ght-spinlock-unlock PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

The optional genuine ELF is hash-gated and never included. Direct
diagnostics exercise exact selected-word/GPR/neighbour preservation;
64 genuine acquire/release cycles and cap; independently owned
words; invalid pointers; held-word tamper/forgery and unknown,
unowned/foreign/default/duplicate refusals; prior sibling trylock
still unsupported.
