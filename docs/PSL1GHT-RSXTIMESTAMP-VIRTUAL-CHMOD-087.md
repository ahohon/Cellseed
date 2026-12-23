# Explicit virtual-only rsxtimestamp log chmod (0.87)

Primary pinned [PSL1GHT sys/file.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/file.h) declares raw834 sysLv2FsChmod(path, s32 mode) returning signed s32 status. Actual guest calls it on the already opened exact log path, mode0644.

The existing append-only single virtual file now stores its creation mode as internal metadata and exposes a separate opt-in pre-start enable_rsxtimestamp_virtual_chmod(). Only the selected rsxtimestamp append profile may enable it. Only an existing live file, exact bounded path bytes, and observed mode0644 are admitted. No native chmod, host filesystem path, broad metadata changes, mode variants, other files or other FS calls are admitted. The opcode commits virtual mode and increments a dedicated chmod count. Descriptor, data, quotas, open/close state and unrelated guest memory remain unchanged. Closed/missing file, alternative path/mode, bad pointer and missing prerequisite do not synthesize success. Previous default/legacy profiles remain unchanged, and 0.86 raw834 natural stop stays exact.

Pinned unchanged public rsxtimestamp plaintext ELF SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4: raw834 at PC0x21474 completes for exact path and mode; 1 successful virtual open, 1 virtual chmod, mode0644, 0 writes/closes/bytes. Guest proceeds to new natural memory-fault at sysPrxForUser:0x1573dc3f (lwmutex_lock), PC0x1ff0ea8, mapped control 0x200000e0, timeout0, after 4,253 retired/34 imports. No mapped lock permission was added; generic HLE output/span access remains excluded. No GCM context or publication, game, frame, FPS or successful process exit.

```
make test-rsxtimestamp-chmod
make test-public-psl1ght-rsxtimestamp-chmod PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

Release direct 86 checks and actual observer 42 checks. The 0.86 observer retains exact prior raw834 stop; previous append/legacy RAMFS checks also remain passing. External ELF hash-gated and not bundled.
