# Explicit owned main-stack page metadata reference (raw 351)

Independent narrow API reference, not a complete LV2 memory attribute
implementation. The pinned public ps3autotests revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc` has no independent memory/time
sample; its process query fixture stops earlier at raw18. This new test
uses only independently authored guest instructions, not a changed
original ELF or external captured output.

Primary shape and independent emulator reference:

- [PSL1GHT public memory constants, pinned revision 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/memory.h), blob `3f8ec7a521c8f2d13bc281e913d9eb097b7e5e25`, identifies read-write `0x40000` and PPU-thread access `8`.
- RPCS3 [`sys_memory.h`](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_memory.h) blob `1f897a8f3a29b0f5d7b1a5d71fd6f440aa419f8b` declares two BE64 and two BE32 fields (24 bytes total); [`lv2.cpp`](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp) blob `15cc753c3f017cca5e99d0a053722508d1877de0` assigns raw 351; [`sys_memory.cpp`](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_memory.cpp) blob `91a3bb587ea27d6faa4d15e20e25cb8113ca6a66` independently models stack pages with read-write/PPU-thread/4096/zero. Its other rights/protection branches are TODO and **not** admitted here. These are source identities, not physical PS3 calibration.

`enable_owned_main_stack_page_query()` is available only as an explicit
host pre-entry option, not enabled by CLI. It is mutually exclusive with
the thread-pair scheduler. Raw351 takes an address and output pointer.
Require the actual pinned main CPU and memory owner, current SP and
queried byte within the currently mapped owned main stack, and a complete
8-byte-aligned writable 24-byte output within that same stack. Return the
constant BE64 read-write tag, BE64 PPU-only tag, BE32 4096-byte reference
page size and BE32 zero padding, then r3=0. Both currently supported stack
sizes are multiples of the model's 4KiB guard/page unit; neither addresses
nor physical permissions are PS3 claims. No target contents, host memory,
worker stacks, executable/heap/other mappings, or actual host permissions
are inspected. Unsupported requests stop before any writes; default raw351
remains unhandled. The same process cannot run a different CPU/memory
under this selected profile. No physical timing or game claim.

```
make test-owned-main-stack-page-query
```

Owned tests execute real `li r11,351; sc` and (on successful query) guest
`li r11,3; sc` to exit. Full main stack words and code guards are compared,
including both stack sizes, query first/last bytes, misaligned in-page
query, output overlap, bounds, high addresses, guard, invalid SP, default
refusal and cross-owner/pair setup exclusion. Strict refusal tests preserve
all output and retry retires zero. No external input is distributed.
