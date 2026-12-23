# Explicit first owned initial TLS lightweight mutex creation (0.89)

ABI evidence: [ELF gABI PT_TLS](https://gabi.xinuos.com/elf/08-pheader.html#thread-local-storage), [PPC64 ELF ABI](https://refspecs.linuxfoundation.org/ELF/ppc64/PPC-elf64abi-1.7.html), and the previous 0.81 profile establish the private validated TLS data extent, not the entire reserved slot, and r13 TP. Pinned [PSL1GHT lv2/mutex.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/mutex.h) declares a 24-byte lightweight mutex and 16-byte attributes. [RPCS3 primary ABI](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_lwmutex.h) independently establishes 8-byte control alignment, owner/waiter, queue identity and free owner marker.

Original pinned rsxtimestamp PT_TLS memsz0x780, filesz0, align8. Active initial TLS data starts at 0x1fd1000, r13=0x1fd8000; the genuine next control 0x1fd15d8 is offset0x5d8 and all 24 bytes are inside the actual initialized extent. This is not a broad permission on the 64KiB reserved slot. Original control starts pristine, attribute at immutable0x10000300 carries priority2/recursive0x10/name0.

Explicit pre-start enable_initial_tls_lwmutex_create() requires the 0.88 profile and a sole admitted CPU/memory, active initial TLS, exact current TP, exact target, fully validated owned TLS range and CPU coverage, immutable exact attributes, pristine first 20 control bytes, queue limit and no overlap. The existing verified queue creation commits a real process-local object and retains padding. Raw process exit retires this record. General HLE output/span access, instruction fetch, cross-Memory DMA, other TLS addresses, lock/unlock/destroy, duplicate/dirty state and broader TLS lifetime behavior are not added. The inspection helper only checks active loader-recorded data bounds; it does not itself grant memory access.

Unchanged public finalized plaintext rsxtimestamp ELF SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4 successfully creates the first TLS mutex and progresses to 4,680 retired/37 imports. Next genuine memory-fault NID0x2f85c0ef (lwmutex_create), PC0x1ff0e88, second TLS target0x1fd1698 (offset0x698), same attr0x10000300. No second TLS create here; previous 0.88 stop remains exact. No GCM context or publication, game, frame, FPS or successful process exit.

```
make test-public-psl1ght-initial-tls-lwmutex PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

Release direct 264 checks /311 total. Probe includes a separately altered PT_TLS memsz0x5d0 diagnostic copy (never executed as original), demonstrating that a CPU-covered address outside actual TLS ownership remains refused. Previous 0.88 and 0.81 observers still reproduce exact prior stops. External ELF hash-gated and not bundled.
