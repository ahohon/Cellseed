# Explicit reference SPU resource limit configuration (raw syscall 169)

Pinned public PSL1GHT sys/spu.h declares sysSpuInitialize(u32 spus,u32 rawspus)
as raw syscall169, requested total 1..6 and up to five raw SPUs; the pinned
original SPURS sample requests (6,0). The independent reference
sys_spu_initialize checks raw count <=5 then normalizes the empty-process
capacity to six, setting max_raw and max_spu=6-max_raw. The implementation
records the actual requested total and raw reservation and the independent
reference configured managed limit; this is deliberately not a physical
capacity measurement or an allocator/scheduler.

Separate explicit opt-in permits a single logical main-PPU request in an
already initialized TLS process, no worker-pair or reconfiguration.
Require full-width unsigned values total1..6, raw0..5 with raw<=requested
(conservative subset of SDK requested total). Configure bounded state
requested_total, raw_limit and managed_limit=6-raw. Return status zero only
after successful state publication. Nothing creates raw or managed SPU
objects/threads, LS, task/workload, mailbox, interrupt, event, runtime or
scheduling. Foreign CPU/memory, out-of-bounds/high bits, repeated requests,
and disabled profile refuse atomically. Default/strict remains unhandled
raw syscall169. Actual memory/user quota/clock/TTY are unchanged.

The actual pinned original MIT PSL1GHT SPURS source sample (plaintext ELF
SHA256 a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6)
naturally reaches raw169(6,0) at 2,093 retired/17 imports with the separately
verified process32 loader. Optional state configuration allows the actual
guest to continue through the first printf's real locks, then naturally
stops on the next TLS lwmutex create (sysPrxForUser:0x2f85c0ef), PC0x1ff01b8,
2,644 retired/22 imports, memory fault. Actual owned TLS target0x1fd15d8,
immutable attr0x100005f8 reads sixteen bytes words2,0x10,0,0; target six
words zero, no TTY output. No SPURS task creation or scheduling has occurred.
No unsupported startup call is bypassed.

Direct tests use original sample startup to reach the actual syscall trap,
then owned controlled variations of argument registers only. Verify all 26
admissible request pairs; for each repeat refusal retains state, registers,
user quota, memory, imports, clock and empty TTY. Eight invalid argument
pairs include high bits and invalid count combinations, plus disabled
profile and foreign CPU/memory controls. Neither modified instructions nor
sample output are supplied to guest code. Original execution test separate.

Primary sources:
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/spu.h
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/spu/spurs/source/main.c
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_spu.cpp
Reference behavior is not independently calibrated physical hardware.

Run make test-public-psl1ght-spurs-resource-limits SPURS_ELF=/path/to/spurs.elf
and build/inspect_psl1ght_spurs_startup /path/to/spurs.elf --spu-limits.
