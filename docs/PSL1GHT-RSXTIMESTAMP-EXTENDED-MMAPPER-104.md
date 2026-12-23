# Extended private mapper physical budget (0.104 proof)

This opt-in model separates a **64 MiB experimental shared physical budget**
from the unchanged 32 MiB user-heap virtual capacity. It is not a claim about
a PS3's entire memory or a commercial title's memory requirements. The prior
profiles' 4/32 MiB quotas remain unchanged. Heap allocations and both mapper
objects charge the same budget; the zeroed private backing for a second object
is committed only after all request, owner, output and quota validation.
The first mapped 1 MiB object remains unchanged, the second object has no
EA mapping or host pointer exposure. Both objects and heap allocations are
reaped on guest process exit in this profile.

The distinct second opaque ID is model-local, not an address. The second
request is not restricted to the observed 33 MiB: any positive 1 MiB-multiple
within available bounded quota is admitted with exact flags 0x400, subject
to the established process/CPU/address-space and aligned-output invariants.
The documented CELL_EALIGN (0x80010010) applies to zero and nonmultiples;
CELL_ENOMEM (0x80010004) to budget or backing allocation failure. Requests
above the 32-bit physical size representation, other flags, foreign state,
invalid outputs and further object slots are explicit model limits. There
is no host filesystem, general mapper API, process sharing, address search,
or fake allocation.

Primary pinned PSL1GHT sys/memory.h defines SYS_MEMORY_PAGE_SIZE_1M=0x400.
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/memory.h
Reference sys_mmapper_allocate_shared_memory validates nonzero aligned size,
creates a distinct owned object, writes the ID only on success, and accounts
against the memory container with ENOMEM on insufficient capacity.
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_mmapper.cpp
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/ErrorCodes.h

The positive/negative direct set exercises 1, 2, 33 and 63MiB allocations,
shared heap exhaustion, capacity recovery, zero/unaligned/overflow requests,
foreign CPU/TLS/invalid output/unsupported flags and refusal of a third slot.
The pinned unchanged open rsxtimestamp ELF (separately supplied, SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) naturally
allocates its second 33MiB object at 11,093 retired instructions. Quota
64→63→30MiB. Its new natural boundary is raw337 search-and-map at PC0x20e2c
after 11,109 retired instructions / 65 attempted imported calls. The guest
requests reservation0x20000000, object0x08000002, flags0x40000,
output0xd0100720; the unsupported map leaves output and backing untouched.
The exact 59-byte stdout and private RAMFS log remain equal; GCM context,
accepted RSX publications and game/physical-frame execution remain absent.

Run `make test-public-psl1ght-rsxtimestamp-extended-mmapper PSL1GHT_ELF=/path/to/rsxtimestamp.elf`.
The previous `--pad-init` run remains at the second allocation.
