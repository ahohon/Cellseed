# Explicit second owned initial TLS lightweight mutex creation (0.90)

The earlier [0.89 profile](PSL1GHT-INITIAL-TLS-LWMUTEX-089.md) validates the first control inside the active initial TLS extent; it still refuses the second target. The same independently established ABI applies to a second distinct 24-byte control: the pinned [PSL1GHT mutex declarations](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/mutex.h), [ELF gABI PT_TLS](https://gabi.xinuos.com/elf/08-pheader.html#thread-local-storage), [PPC64 ELF ABI](https://refspecs.linuxfoundation.org/ELF/ppc64/PPC-elf64abi-1.7.html), and [RPCS3 ABI definitions](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_lwmutex.h). No third-party implementation was copied.

The immutable attribute is priority 2 / recursive 0x10 / name 0 at 0x10000300. The exact second control address is 0x1fd1698 (offset 0x698 of loader-recorded initial TLS data 0x1fd1000; 24 bytes fit the actual PT_TLS memsz 0x780, not just the reserved slot). Sole CPU/memory, true loader TLS ownership, current TP 0x1fd8000, first real live queue record and pristine control words are required. The explicit second pre-start gate is separate from the first gate, so 0.89 callers retain their old stop. Success commits a distinct queue ID, retains surrounding bytes/padding, and does not change the first queue. Raw process exit retires both owned TLS queue records. Other TLS addresses, lock/unlock/destroy, duplicate/dirty state, arbitrary HLE/span access, instruction fetch and cross-Memory DMA are still refused.

Hash-pinned, unchanged public plaintext rsxtimestamp ELF (SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) now reaches 4,816 retired / 38 imports after successfully creating the second TLS mutex; prior 0.89 replay gives 4,680 / 37. Next genuine refusal is lwmutex_create NID 0x2f85c0ef, PC 0x1ff0e88, target 0x1fd1758 (offset 0x758), same immutable attribute. No third create is admitted. No GCM context, publication, render, physical game frame, FPS or successful process exit is claimed.

Release: the existing observer passed 264 direct and 312 total checks; the new second mode passed a cumulative 563 direct / 615 total checks. The short-template mutation retains the first extent but excludes the second; the second is refused despite CPU-slot coverage. Diagnostic third-state observation checks the naturally reached pristine, owned control. External ELF is neither bundled nor modified.

```
make test-public-psl1ght-initial-tls-lwmutex PSL1GHT_ELF=/path/to/rsxtimestamp.elf
make test-public-psl1ght-second-initial-tls-lwmutex PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```
