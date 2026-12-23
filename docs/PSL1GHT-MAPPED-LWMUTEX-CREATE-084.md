# Explicit first mapped lightweight mutex creation (0.84 experiment)

Primary pinned [PSL1GHT lv2/mutex.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/mutex.h) declares sysLwMutexCreate returning s32, a 24-byte control structure (64-bit lock variable, four 32-bit words), 16-byte attributes, priority=2 and recursion=0x10. The [RPCS3 primary ABI header](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_lwmutex.h) independently establishes 8-byte control alignment, owner/waiter BE32 words, free owner marker 0xffffffff, and queue ID class 0x95000000. Neither source implementation nor proprietary SDK data is copied.

The previous mapped CPU-only backing remains inaccessible to generic HLE output/span access. New explicit pre-start enable_mapped_lwmutex_create() requires the 0.83 mapping profile and permits **only** the observed startup control at 0x200000e0, with admitted sole CPU/memory, active TLS and mapped object, fully covered 24-byte alignment, and the immutable readable 16-byte attribute block at 0x10000300. The observed attributes (priority 2, recursion 0x10, empty name) must match. The first 20 control bytes must be pristine; padding remains unchanged. The existing verified queue creation code validates limits/overlap, creates one distinct process-local queue, writes the standard owner/waiters, attributes, depth and ID, then returns CELL_OK. A mapped record is retired at raw process exit before backing disappears. Duplicate, dirty control, alternative mapped targets, bad pointers, foreign context, non-opt-in and mapped lock/unlock remain explicit stops. No generic HLE data/output permission, DMA, RSX IO, or executable access is added.

Pinned unchanged rsxtimestamp plaintext ELF SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4: previously stopped at mapped sysLwMutexCreate after 3,936 retired / 32 imports. Newly executes that import, then a later existing lwmutex unlock; next natural CPU stop unsupported-instruction at PC 0x21348 opcode 0x4e000000 after 4,130 retired / 33 imports. No GCM context or publication, game, frame, FPS or successful process exit is claimed. Final Release observer: 320 checks total, 286 direct. Earlier 0.83 (270,817 checks) and 0.82 (8,404 checks) observers reproduce exact prior stops.

```
make test-public-psl1ght-mapped-lwmutex PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

External ELF is hash-gated and not bundled.
