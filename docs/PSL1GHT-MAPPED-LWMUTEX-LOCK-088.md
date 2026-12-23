# Explicit first uncontended mapped lightweight mutex lock (0.88)

Primary pinned [PSL1GHT lv2/mutex.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/mutex.h) declares s32 sysLwMutexLock(sys_lwmutex_t*,u64 timeout). The [RPCS3 primary implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_lwmutex_.cpp) confirms that the uncontended fast path changes a free owner marker to the requesting CPU's thread ID and returns CELL_OK without a change of recursive count or waiter. Existing Cellseed's independently verified single-CPU lock already implements this behavior on admitted ordinary control ranges.

Explicit pre-start enable_mapped_lwmutex_lock() requires the 0.84 mapped mutex creation profile. Exclusively the exact observed 24-byte mapped control at 0x200000e0, with mapped backing, sole admitted CPU/memory, active TLS and physical object, is eligible. The timeout must be 0; a matching live queue, attrs0x12, empty name, matching guest queue ID, free owner, no waiters, and zero depth are required. The existing lock handler writes owner1 (local model primary thread, not a physical PS3 ID guarantee) and CELL_OK. Queue ID, attributes, waiter/depth, padding, adjacent words and other guest registers are preserved. No contention, recursive/duplicate acquisition, other mapped object, foreign CPU, corrupt control, mapped unlock/destroy, or general HLE read/write/output permission, DMA, RSX IO or executable mapping is added.

Pinned unchanged public rsxtimestamp plaintext ELF SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4: actual mapped lwmutex_lock succeeds, then the existing ordinary lwmutex_lock on EA0x10051428 executes. Next natural memory-fault: sysPrxForUser:0x2f85c0ef (lwmutex_create), PC0x1ff0e88, destination0x1fd15d8 and attr0x10000300, after 4,544 retired /36 imports. Mapped mutex owner1 is genuinely retained. Existing virtual RAMFS remains open with zero bytes, one open/one chmod. No GCM context or publication, game, frame, FPS or successful process exit.

```
make test-public-psl1ght-mapped-lwmutex-lock PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

Release direct 313 checks and 357 total including actual observer. Prior 0.87 exact mapped-lock stop and 0.84 milestone remain unchanged. External ELF hash-gated and not bundled.
