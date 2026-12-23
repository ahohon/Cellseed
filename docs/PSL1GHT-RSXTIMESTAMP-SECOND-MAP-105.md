# Second owned mapper object: real GCM initialization boundary

The previous explicit two-object allocation profile held a distinct, bounded
private physical object with no CPU-visible EA. This stage adds raw syscall 337
search-and-map for that second object within the process-owned reservation. It
finds the first completely free 1MiB-aligned extent, preserves the first owned
mapping, validates the live ID, ownership, alignment, flags and stack output,
and commits only the already charged backing and output. A second mapping of
the same object, invalid outputs, foreign CPU/TLS, unknown flags/IDs or a
different reservation are explicit model limits. No extra physical charge,
host pointer, generic HLE output permission, instruction-fetch permission,
or SPU DMA admission is created. Cross-object spans remain refused.
Guest process teardown removes both mappings and returns quota.

Primary reference:
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_mmapper.cpp
`sys_mmapper_search_and_map` validates reservation base/object/page alignment,
allocates an aligned VA extent in that reservation, only commits result on
successful mapping, and retains the physical shared-memory resource. This
profile is single-process/private and deliberately does not implement sharing,
aliasing or arbitrary dynamically reserved regions.

Direct tests cover all 64KiB boundaries within 1, 2, 33 and 63MiB distinct
mappings, first-object retention, cross-object guards, non-executable
backing, general HLE and cross-Memory copy refusal, output atomicity, wrong
reservation/ID/flags/address/owner and process teardown. Actual unchanged open
rsxtimestamp (separately supplied, SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) maps
33MiB at 0x20100000 after 11,109 guest instructions, quota still 30MiB.
It then naturally reaches the real cellGcmSys _cellGcmInitBody NID 0x15bae46b
after 12,247 instructions / 76 attempted imported calls, PC0x1ff0258.
Actual arguments: context output0x10011190, command1MiB, IO32MiB,
IO EA0x20100000. CPU backing exists; ordinary HLE/RSX IO admission is still
explicitly unavailable, so no successful GCM initialization, resource
publication, physical frame or game execution is claimed. Output and guest
registers remain untouched. Both private stdout and RAMFS log preserve the
exact 59-byte startup line.

Run `make test-public-psl1ght-rsxtimestamp-second-map PSL1GHT_ELF=/path/to/rsxtimestamp.elf`.
The previous `--extended-mmapper` profile retains its original raw337 stop.
