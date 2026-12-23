# Authentic PSL1GHT rsxtest: bounded large mapper resource

New explicit host-only Memory::enable_large_mmapper_quota() must be invoked
before stack, TLS or mappings and after the existing large user arena.
It enables the existing private two-object quota profile and selects a
finite 160 MiB resource budget. The default 4 MiB, large 32 MiB and
extended 64 MiB paths are unchanged. This value is an isolated host model
budget, not a physical PS3 available-RAM claim. The actual open source
requires a 128 MiB IO buffer aligned to 1 MiB; ordinary allocator overhead
produces a 129 MiB memory-object request. The budget admits that resource
and the existing first 1 MiB allocation while retaining room for bounded
other allocations. It is not a request-size whitelist or forced success.
The old mapper alignment, availability, zero-fill, allocation failure,
ownership, mapping, bounds, and teardown checks remain unchanged.

Primary evidence: [PSL1GHT rsxtest source](https://github.com/ps3dev/PSL1GHT/tree/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtest)
defines HOSTBUFFER_SIZE=128 MiB in include/rsxutil.h, allocates a host
buffer by memalign, calls rsxInit, and uses an uncompressed linear
X8R8G8B8 + Z24S8 surface and linear A8R8G8B8 texture.
[PSL1GHT sys/process.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/process.h)
defines the actual 32-byte process parameter declaration and the preceding
process32 patch validates its stack size and malloc page size. See that
separately verified prerequisite; this patch does not change loading.
The same publicly documented sysMMapperAllocateMemory, raw337 (0x151) mapping,
and backing semantics from the previous models are used. No external
source is copied into Cellseed.

The pinned source was compiled without modifications with official open
PSL1GHT toolchain, source-built rsx-cgc, and ordinary plaintext ELF
postlink. Finalized rsxtest.elf SHA-256:
b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b.

Observed actual guest: before the new profile, legacy 64 MiB returns
CELL_ENOMEM at the 129 MiB request, preserving its caller output.
New profile with the original unchanged guest allocates the real zeroed
129 MiB second object, ID 0x08000002, at retired 3554, 27th import, with
30 MiB available afterward and no EA yet. Raw337 (0x151) genuinely maps it at
0x20100000, retired 3570, preserving both first and second objects.
The next natural memory refusal is sys_lwmutex_create nid 0x2f85c0ef,
PC 0x1ff0e88, opcode 0x44000002, retired 5359 / 42 imports.
Actual target 0x01fd15d8 and immutable attribute 0x10012e40, words
2,0x10,0. This separate title's attribute address is not admitted by
the existing rsxtimestamp-specific profile. No GCM context, FIFO
publication, draw, texture, game frame or guest exit has occurred.

Run make test-public-psl1ght-rsxtest-large-mapper RSXTEST_ELF=/path/to/rsxtest.elf
for the SHA-pinned witness. The same test independently exercises
the old quota, configuration before setup, malformed/oversize requests,
160 MiB cap charged by first 1 MiB and second 159 MiB, real first/last
mapping bytes, adjacent guards and complete cleanup. No host files or
game data are touched. The large IO reverse mapping limit is not changed
here; larger RSX registration, if subsequently reached, needs separate
validation.
