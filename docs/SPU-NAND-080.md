# SPU NAND: four-word bitwise complement of AND

Primary IBM *SPU Instruction Set Architecture*, v1.2, January 27 2007,
page 112: https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=112

Required v1.0, RR encoding `00011001001 RB RA RT`. Each destination
bit is zero only when both corresponding source bits are one. All four
32-bit words are independent; source and target can alias, and FPSCR
and local store remain unchanged. The direct arithmetic truth-table
oracle tests 116,096 four-word vectors: each bit in every word with all
four bit-pair patterns, all source register identity pairs and all five
alias partitions, and all 65,536 halfword patterns in mixed word lanes.
Complete GPR/FPSCR/PC/LS state is checked after zero budget, step and
bounded run. Release and ASan/UBSan pass.

The pinned original public ALU ELF produces 54,327 records / 3,435,831
bytes exact against both modern and historical references (+882 records,
+52,038 bytes over 0.79). The observer independently verifies all 441
actual NAND instructions including complete GPR, FPSCR, local-store,
mailbox and host state. The same 256KiB fixed current sink and 4MiB
cumulative cap yield 26 explicit drains totaling 3,408,219 bytes and a
27,612-byte committed tail. Aggregate SHA256
`15eb26c2f30b111629fead62fb18f6d6c8acc7560cf0d00d7aeb2e6457d18957`.
Next genuine unsupported opcode `0x49208182` at PC `0x5394` after
8,273,164 retired instructions; atomic repeated refusal is verified.
Prior 0.79 checkpoint independently verified 53,445 records / 3,383,793
bytes and natural NAND refusal at PC `0x4fa4` with 8,155,966 retired.
No external ELF/reference included, no guest exit, PS3 frame, commercial
game or gameplay FPS claim.

```sh
make test-spu-nand-080
make build/inspect_public_spu_nand_080
python3 -B tools/verify_public_spu_nand_080.py build/inspect_public_spu_nand_080 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```
