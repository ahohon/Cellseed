# SPU EQV: bitwise equivalence

Primary IBM *SPU Instruction Set Architecture*, v1.2, January 27 2007,
page 114: https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=114

Required v1.0, RR encoding `01001001001 RB RA RT`. Each destination
bit is one if the matching input bits are equal. All four word slots
are independent; aliasing preserves source values and FPSCR/local
store remain unchanged. The direct arithmetic equality-table oracle
checks 116,096 four-word vectors: each bit in every word with all four
bit-pair patterns, all source register identity pairs and all five
alias partitions, and all 65,536 halfword patterns in mixed word lanes.
Complete GPR/FPSCR/PC/LS state is checked after zero budget, step and
bounded run. Release and ASan/UBSan pass.

The pinned original public ALU ELF produces 54,789 records / 3,463,026
bytes exact against both modern and historical references (+462 records,
+27,195 bytes over 0.80). The observer independently verifies all 441
actual EQV instructions including complete GPR, FPSCR, local-store,
mailbox and host state. The same 256KiB fixed current sink and 4MiB
cumulative cap yield 26 explicit drains totaling 3,408,219 bytes and a
54,807-byte committed tail. Aggregate SHA256
`e393700a892ca716812cfeae24b21bcef13dc0e63bee16c7dd9ef5b338045048`.
Next genuine unsupported opcode `0x15404102` at PC `0x5684` after
8,334,052 retired instructions; atomic repeated refusal is verified.
Prior 0.80 checkpoint independently verified 54,327 records / 3,435,831
bytes and natural EQV refusal at PC `0x5394` with 8,273,164 retired.
No external ELF/reference included, no guest exit, PS3 frame, commercial
game or gameplay FPS claim.

```sh
make test-spu-eqv-081
make build/inspect_public_spu_eqv_081
python3 -B tools/verify_public_spu_eqv_081.py build/inspect_public_spu_eqv_081 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```
