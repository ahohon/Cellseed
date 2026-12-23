# Explicit bounded sparse CELL_LV2 static image (0.76 experiment)

This is a loader/CPU data compatibility step, not a graphics execution claim.
The default compact profile remains strict. An explicitly supplied
`ElfOptions{false,true,false,true}` admits up to eight disjoint,
64 KiB-aligned, non-executable high load regions in the interval
[0x10000000, 0x20000000), with no more than 16 MiB of backing altogether.
Only the observed read-only and read-write flags are accepted. Ordinary
32 MiB flat RAM is neither enlarged nor charged for sparse data. Each
region has separate backing; holes and cross-region accesses are
unmapped, and CPU writes/HLE output to read-only sparse regions are
refused. Cross-Memory copies involving high backing are refused so SPU
DMA does not gain access to this new mapping. Instruction fetch remains
restricted to the original flat region.

The high images are staged before installation; malformed ELF and sparse
region validation failure leave the original guest memory unmodified.
The exact actual pure zero-initialized TLS template at the end of one low
RW load is admitted, as is the observed empty process-parameter record
with alignment eight. The existing compact 8-byte entry ABI is unchanged.
PRX binding still requires matching validated static backing and refuses a
changed high range. No arbitrary dynamic high mapping or PS3 MMU claim.

The official open-source PSL1GHT rsxtimestamp sample was compiled with the
public SDK, then finalized using the SDK's standard plaintext ELF steps.
The original finalized ELF, not included here, is pinned by SHA256:
`a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`.
See [PSL1GHT pinned CRT/linker](https://github.com/ps3dev/PSL1GHT/tree/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/crt)
and the [ELF gABI TLS definition](https://gabi.xinuos.com/elf/08-pheader.html).
The original final ELF has high RO region 0x10000000..0x100006e0 and
high RW 0x10010000..0x100515f0; entry descriptor resolves entry and TOC
0x103f4; pure-TBSS template VA0x565b0, memsz0x780. Test verifies all
high data and BSS bytes against source. The original guest genuinely
retires 74 instructions and reaches first unsupported import
sysPrxForUser:0x8c2bb498 (sysSpinlockInitialize, from the pinned SDK
header/export list), PC0x1ff11a8; aligned r3=0x100512a8 and pointed word
zero. GCM context and accepted FIFO publications remain zero. No rendering,
frame, successful guest exit, game or speed claim.

Commands (external ELF supplied by caller, never distributed here):

```
make test-sparse-image
make test-public-psl1ght-sparse PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

The latter checks SHA before execution. Default refusal and eleven
mutations cover executable or invalid flags, out-of-range/heap collision,
overlapping and oversized backing, physical-address/alignment mismatch,
invalid TLS/file template, invalid process alignment and truncated entry
descriptor. Independent owned sparse-memory checks include holes,
permissions, copies, PPU store fault, and legacy stack/heap separation.
