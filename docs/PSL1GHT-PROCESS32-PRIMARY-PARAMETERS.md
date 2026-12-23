# Explicit bounded PSL1GHT 32-byte process parameter record

Primary SDK `sys/process.h` at pinned revision
280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca declares the eight-word
`sys_process_param_t` and `SYS_PROCESS_PARAM` macro using size32,
magic13bcc5f6, version00009000, SDK00192001, signed priority,
stack bytes, allocator page1MiB and default PPC segment zero.
The existing loader's optional 40-byte process record remains unchanged,
as do default/strict and all non-ELF rejection paths.

A separate explicit option admits the new record only with flags zero,
file and memory length exactly 32, matching VA/PA, aligned file offset and
VA, bounded low guest/file ranges, and exact readable PT_LOAD mapping.
No duplicate record, unknown versions, SDK values or reserved PPC
segment. Admit only ordinary nonprivileged PPU priority metadata0..3071
(reference create/set priority bounds), actual supported stack byte
sizes64KiB and1MiB (existing guarded allocator), and malloc page1MiB.
No scheduling or arbitrary page semantics are inferred. Return the actual
record metadata and leave explicit stack and page/argument initialization
to the caller using existing owned memory API. Fail atomically before
guest image installation.

Verified original open PSL1GHT source-built `spurs.elf` SHA256
a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6
(MIT sample; pinned main.c Git blob e5266bd1bfadfc20e3c613255762c09642b26d07,
Makefile96e2db9844cf9aa35daf1c861b802ef204e12304; original raw ELF
4835725e38db96a99881d65d280a051cdbf90a72a7246fe2d2e6613a47a5ef40)
contains actual stack64KiB priority1001 and selected record.
Official open ps3dev nightly-2026-12-18 Linux x64 archive SHA256
3bba4b949e1c01f6bda368faab309045af54799ee971e955f81dc5d0a3faa929,
verified SHA and MIT license; ordinary ELF make rule, ppu-strip/sprxlinker
before any SELF rule, no SELF or commercial content. On prior strict
loader rejected before any guest instruction. New optional bounded
record with previously verified generic CRT startup profiles reaches
genuine sys_spu_initialize(6,0), raw syscall169 PC0x10638,
2,093 retired /17 imports, unsupported, no output or threads.

Also verified original open PSL1GHT rsxtest ELF
b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b
has the equivalent record with actual 1MiB stack; independent loader
test and exact stack guards pass. No rsxtest execution is claimed here.
Both original ELFs are external and unbundled. Tests exercise actual
record parsing and private mutated copies only (no mutated guest runs):
both supported stack sizes, priority boundaries and atomic rejection of
21 invalid header/fields/mapping/default-profile controls per fixture.
Previous static1 explicit 40-byte regression retains its exact behavior.

Sources:
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/process.h
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/spu/spurs/source/main.c
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_ppu_thread.cpp

Run make test-public-psl1ght-spurs-process32 SPURS_ELF=/path/to/spurs.elf,
or build/psl1ght_process32 /path/to/rsxtest.elf. Observer
build/inspect_psl1ght_spurs_startup /path/to/spurs.elf --psl1ght-parameter.
