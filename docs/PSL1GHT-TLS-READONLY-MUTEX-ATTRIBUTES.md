# Owned startup TLS mutex attributes at independent immutable addresses

Explicit host-only enable_tls_ro_lwmutex_attributes() requires the
existing initial TLS create profile before startup. It does not expand
the target-slot set, owner, queue, scheduling or locking semantics.
Existing strict and rsxtimestamp-specific modes remain unchanged.

Pinned primary [PSL1GHT lv2/mutex.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/mutex.h)
defines the 16-byte attribute as protocol u32, recursion u32 and
8-byte name. The existing bounded owned startup control path already
requires protocol 2, recursion 0x10, zero name, complete zero
uninitialized control state, actual TLS owner and ordered slots.
With the new gate, another read-only, aligned, 16-byte backed span
in that same process's validated high sparse static image is admitted.
No guest data writes to that attribute, permission changes,
hard-coded address of the new title, or fabricated mutex success.

The unchanged original open rsxtest.elf, SHA
b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b,
genuinely creates three TLS controls 0x1fd15d8, 0x1fd1698, 0x1fd1758
from immutable attribute 0x10012e40, at retired 5359, 5495, 5631.
Each receives a distinct owned queue, free owner, no waiters, flags
0x12, depth zero; total actual queue count 7. The next actual natural
stop is raw syscall **809 decimal** (0x329, sys_fs_fstat) at PC
0x2acdc, opcode 0x44000002, fd1 output 0xd0100670, retired 5806 /
45 imports. No GCM context or FIFO publication, graphics, game or exit.

The optional witness make test-public-psl1ght-rsxtest-tls-ro
RSXTEST_ELF=/path/to/rsxtest.elf runs the exact SHA-pinned unchanged
original after the separate large-mapper and process32 checkpoints.
It also tests explicit gate off, malformed alignment, out-of-range,
wrong target, incorrect TLS pointer, altered protocol/recursion/name
in test-instance image copies, writable stack/sparse copies,
nonzero control, foreign CPU, duplicate create, and adjacent guards.
Release and ASan/UBSan 696 checks pass. No general mutex scheduling.
