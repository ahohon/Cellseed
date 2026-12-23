# Explicit uncontended initialized sparse spinlock acquisition (0.79)

The pinned open-source [PSL1GHT header](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/spinlock.h)
and [exports](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/liblv2/exports.h)
declare void sysSpinlockLock(s32*) and NID0xa285139d. The [RPCS3 primary source](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_spinlock.cpp)
uses the big-endian held marker 0xabadcafe after a successful exchange
from zero. That marker is used as an explicit software-model value,
not claimed to be a hardware-observed PS3 lock representation.

Separate pre-start opt-in `enable_sparse_spinlock_lock()` requires
the previous explicit spinlock-init and address-reservation profiles.
Only the sole admitted CPU and aligned high-RW words initialized in
this profile are admitted. At most 64 initialized words are tracked
in bounded metadata. An uncontended zero word is changed to the
reference marker and recorded as owned, preserving GPRs for this void
ABI. Already owned, unknown, nonzero, foreign or inaccessible words
refuse atomically. Reinitializing an owned lock is refused. A raw guest
write to the held word does not forge a modeled unlock. No waiting,
contention, synchronization with other CPUs, unlock, trylock or
fabricated success/error status for any sibling is implemented. Older
profiles still stop at the first lock import.

The unchanged pinned plaintext official rsxtimestamp ELF (external,
SHA256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`)
now performs two real initializations, reserves virtual address space
via raw330 and genuinely acquires its high-RW heap lock at 0x10051250.
The original guest reaches its first sysSpinlockUnlock
NID0x5267cb35 at PC0x1ff11d8, retired376 /4 imports, with owned
marker still in that word. It stops explicitly. The reservation
remains unbacked; GCM context/accepted publications zero. No physical
RSX frame, game, successful guest exit or FPS claim.

```
make test-public-psl1ght-spinlock-lock PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

The optional genuine ELF is hash-gated and never included. Direct
diagnostics exercise exact selected-word/GPR/neighbour preservation;
64 independent initialized/owned records; invalid pointers;
uninitialized/foreign/default/held/nonzero refusal; forged raw-word
reset refusal; re-init held refusal; unsupported unlock and trylock;
existing actual owned guest exit metadata cleanup.
