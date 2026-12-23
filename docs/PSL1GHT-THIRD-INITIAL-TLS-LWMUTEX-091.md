# Explicit third owned initial TLS lightweight mutex creation (0.91)

The [0.89](PSL1GHT-INITIAL-TLS-LWMUTEX-089.md) and [0.90](PSL1GHT-SECOND-INITIAL-TLS-LWMUTEX-090.md) evidence for the 24-byte aligned control, immutable 16-byte attributes, and [loader-owned PT_TLS extent](https://gabi.xinuos.com/elf/08-pheader.html#thread-local-storage) also applies to the distinct third control. The pinned [PSL1GHT declarations](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/mutex.h) and [RPCS3 ABI definitions](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_lwmutex.h) establish the applicable data layout. No third-party implementation was copied.

The genuine next control is at 0x1fd1758 (offset 0x758). Its complete 24 bytes fit the actual initialized PT_TLS extent 0x780 at 0x1fd1000. Immutable attributes at 0x10000300 are priority 2 / recursive 0x10 / name 0. The separately enabled third profile requires the same sole CPU and memory, exact current TP, both real earlier queue records, owned TLS range and CPU coverage, clean control fields and ordinary no-overlap/capacity checks. Success creates a new queue with independent identity; both earlier records and adjacent/padding bytes are preserved. Process exit removes all three TLS queue records. No other TLS address or generic HLE output/span access, fetch, DMA, TLS lock/unlock/destroy or broader synchronization behavior is admitted.

The unchanged public finalized plaintext rsxtimestamp ELF (SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) now reaches 5,001 retired / 40 imports after the actual third create and ordinary mutex unlock. The third profile's next genuine refusal is the second call to mapped lwmutex_lock NID 0x1573dc3f, PC 0x1ff0ea8, target 0x200000e0, timeout 0, owner 1, no waiters, attribute 0x12, depth 0. The existing mapped lock profile only accepts a free owner: it refuses recursive acquisition atomically, retaining queue and control words. No GCM context, publication, render, physical game frame, FPS or successful process exit is claimed.

Release replay 0.89: 264 direct and 313 total checks, 4,680/37 exact stop. Replay 0.90: 563 direct and 616 total checks, 4,816/38 exact stop. Third observer runs cumulatively 907 direct / 968 total checks; it refuses a separately shortened PT_TLS diagnostic template that covers the first two controls but excludes the third. The pinned external ELF is neither bundled nor changed.

```
make test-public-psl1ght-initial-tls-lwmutex PSL1GHT_ELF=/path/to/rsxtimestamp.elf
make test-public-psl1ght-second-initial-tls-lwmutex PSL1GHT_ELF=/path/to/rsxtimestamp.elf
make test-public-psl1ght-third-initial-tls-lwmutex PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```
