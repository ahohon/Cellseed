# First-generation SPURS instance initialization: genuine next boundary

## Evidence and scope

The pinned MIT PSL1GHT [source](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/spu/spurs/source/main.c), [types](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/spurs/types.h) and [exports](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/libspurs/exports.h) establish the first-generation 4096-byte, 128-byte-aligned object and imported `spursInitializeWithAttribute` (NID `aa6269a8`). Version 2 uses 8192 bytes and is not the observed path.

The immutable original finalized plaintext ELF SHA256 `a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6` naturally makes `memalign(128,4096)` at PC `106ac` after 10271 retired instructions. Return PC `106b0` after 11463 retired gives `20000480`, carried in r28 to the real instance call. The exact original import reaches PC `1ff0a88` at retirement 14218 / 61 imports. Its r3 is the genuine aligned buffer in the existing 1 MiB mmapper backing; r4 is `d0100b00`, the 512-byte initialized reference attribute (revision2, sdk330000, nSpus6, SPU priority250, PPU priority1000, exit1, prefix `samplespurs` length11). The current CPU can read the entire object and guards, but the generic HLE `Memory::data_prefix` explicitly does not admit mapped ranges; SPU reservation/DMA access capability has not been established. This observer is not a loader, lifecycle or allocator implementation.

`build/inspect_psl1ght_spurs_startup /path/to/original.elf --spu-limits-instance-review` captures the before/refusal byte witness and leaves the unhandled import intact. All 4112 instance+guard bytes and 528 attribute+guard bytes are compared across the refusal (4640 total). Registers, quota, clock, TTY and existing mutex count remain unchanged, no semaphores added. Raw snapshots are in the private proof, not a frame or game output. The original guest prints 206 bytes through its normal path and stops with `unhandled-import`. No SPURS instance, group, task, thread, event, semaphore or kernel is created by the unsupported call. No production code is changed.

## Independent open-reference layout and lifecycle

The publicly visible [RPCS3 CellSpurs structure](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellSpurs.h) includes an 8192-byte combined first-/second-generation reference struct with 128-byte alignment; only the first 4096 bytes apply here. Selected offset map for future review (not implemented/copy-pasted): 0x76 nSpus; 0x100..0x8ff first-generation workload synchronization records (16 ×128), each has semaphore ID at relative0x20; 0x980 private semaphore; 0xb00 workload descriptors, 0xd00 system workload; 0xd20/0xd28 PPU handler IDs; 0xd30 SPU group ID; 0xd34 SPU IDs; 0xd5c/0xd60 event queue/port; 0xd68/0xd6c exception state; 0xd70 SPU image; 0xd80 flags; 0xd84/0xd88 priorities; 0xd8c name prefix and 0xd9b size; 0xda0 revision, 0xda4 SDK; 0xdb0 mutex and 0xdc8 condition variable, 0xf00 port multiplexer. Numerous unknown/reserved bytes and atomic fields preclude guessing the remaining state.

The public [initializer and helpers](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellSpurs.cpp) provide a dependency map, not an adequate correctness oracle. It checks memory permission and alignment, stages instance state, creates 16 workload +1 private semaphore, establishes image and normal SPU group, initializes every SPU (six for this sample), creates synchronization and event routing, and requires PPU worker lifecycle/exception support. The current open code visibly has disabled handler creation and disabled SPU kernel entry hookup; its event helper path performs cleanup and returns an error because worker creation is disabled. Returning success by copying those stubs would not be a valid Cellseed result.

## Required milestones, in dependency order

1. Establish an actual guest-owned SPU-accessible reservation/DMA backing model with complete range/permission/ownership proof for the mapped instance, never globally enabling mapped HLE writes. Preserve allocation extent, nonoverlap and rollback. Validate generation, attribute, priorities and capacity as at this boundary.
2. Implement independently tested real LV2 SPU image + normal group lifecycle (create/destroy/join/start when legal), actual group IDs and quota/ownership checks. The public [group reference](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_spu.cpp) budgets 256 KiB local storage per ordinary SPU group member (six = 1.5 MiB) and limits normal unprivileged priorities and count. Only create a genuine group when it owns those resources, not just a success token. Test a pinned open plaintext SPU sample with actual LS, loaded image and valid exit. Existing `load_spu_elf` is a narrow static ELF32 loader and `CooperativePair` a one-PPU/one-SPU test scheduler, not LV2; existing raw169 stores limits only.
3. Implement actual per-member SPU threads, context/MFC channels, normal scheduling, wake/block/join semantics and guest-owned event routing. Ensure SPU image entry is lawful, implemented and verifiable; no proprietary SPURS kernel blob or invented kernel success. Prioritize a small independent open sample over a full SPURS fake.
4. Extend PPU lifecycle/synchronization/event support to coexist in this sparse main process. The existing bounded PPU thread pair and semaphore arrays are isolated models; priority reference profile denies thread-pair setup. Need 17 genuine semaphores, mutex and condition variable with real wait/signal semantics, local PPU event queue capacity42, port connect/disconnect and SPU group event attachment, handler/event-helper execution and exception routing. All new objects must be cleaned up on errors.
5. Only after each subsystem is independently proven, implement transactional first-generation instance initialization, corresponding handler/system service semantics, exit-if-no-work wake, finalize and rollback. Test actual original guest's `spursGetNumSpuThread`/`spursGetSpuThreadId`/`spursGetInfo` against genuine live entities, not synthetic thread IDs. Do not claim game launch from this fixture.

## Combined prerequisite regression

`make test-public-psl1ght-spurs-combined-prerequisites SPURS_ELF=/path/to/original.elf`
selects the exact pinned original and verifies byte-identical observer output with
and without the combined opt-in image/group/thread, event queue/port/receive,
semaphore, lightweight condition, SPU start, signal, bounded DMA GET/tag/PUT,
mailbox/exit and join prerequisites. It verifies the PPU thread-pair setup
continues to refuse coexistence with these sparse profiles. Before and after the
same real instance import it additionally verifies empty image, group, dormant
and running SPU, event queues/ports, semaphore and condition registries. No
service is invoked speculatively; these are dormant gates, not an SPURS kernel.
The original still reaches 14,218 PPU instructions, 61 imports, 206 TTY bytes,
and unhandled `aa6269a8`; all 4,640 object/attribute/guard bytes remain exact.
A multi-PPU worker lifecycle compatible with the sparse main process, real
SPURS kernel and reservation semantics are still required. There is no
production admission change or instance initialization claim.
