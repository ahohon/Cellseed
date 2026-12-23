# SPU AHI: add halfword immediate

Primary IBM *SPU Instruction Set Architecture* version 1.2, January 27,
2007, page 59. Required v1.0, RI10 prefix 00011101.
https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=59

Sign-extend I10 and add to each of eight independent 16-bit cells of RA,
retaining only 16 bits per cell (no carry between cells). Stage all words
before committing, including aliases; no FPSCR or local-store side effect.
Independent signed widened/modular oracle verifies 1,048,576 eight-halfword
vectors, all 1024 immediate encodings crossed with all halfword edge pairs,
all 65,536 halfword patterns in both positions under eight varied immediate
encodings, all register identities and both alias partitions. Complete
GPR/FPSCR/PC/LS step/run/zero-budget and adjacent unimplemented opcode
0x1e000102 atomic refusal covered.

The unchanged pinned actual public ALU progresses through one real AHI at
PC 0x22a0 opcode 0x1d000102, itself independently checked across registers,
LS, FPSCR and host mailbox state, and executes 56 additional instructions
relative to the 0.75 natural boundary. The true next boundary is existing
owned printf format rejection at DSYNC PC 0x16d84, after 7,805,043 retired.
Guest argument points to local-store format (escaped newline):

```
ahi     ([%02d],%d) -> %08x %08x %08x %08x\n
```

Bare `%d` is not implemented by the bounded formatter. No formatter
production behavior, capacity, host ownership or guest state changed; the
new observer recognizes the exact actual format and verifies full atomic
refusal and retry with no extra host response/output. No extra row is
claimed. 50,715 records / 3,223,710 bytes remain exact against both pinned
references, 24 settled drains 3,146,014 bytes, 77,696 committed tail.
Aggregate SHA256 cfaa3fb991cc6a78a217199fbed17fbcb3cb29fab5478606a40369af8d916000.
Prior 0.75 explicit replay at PC0x16d98 after 7,804,911 retired gives the
same output and all historical witnesses. Fixed cumulative 4MiB cap and
current 256KiB fixed sink remain unchanged. No guest exit, game or FPS.

```sh
make test-spu-ahi-076
make build/inspect_public_spu_ahi_076
python3 -B tools/verify_public_spu_ahi_076.py build/inspect_public_spu_ahi_076 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```

Version 0.77 implements the bare `%d` grammar. The 0.76 witness now replays
an explicitly labeled historical-format boundary: the actual pending
record, first AHI, PC, retired count, output and drain metadata are still
observed, but the upgraded host is not asked to capture that record under
this older diagnostic. There is no claim of a current formatter refusal.
