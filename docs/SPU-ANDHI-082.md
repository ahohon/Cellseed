# SPU ANDHI: halfword logical AND immediate

Primary IBM *SPU Instruction Set Architecture*, v1.2, January 27 2007,
page 100: https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=100

Required v1.0, RI10 prefix `00010101`. Sign-extend I10 to sixteen
bits, then independently AND each of eight source halfwords with that
mask. Source/target aliasing is safe; FPSCR/local store remain unchanged.
The direct oracle enumerates matching source/extended-immediate bits
independently of the production replicated mask: 1,048,576 eight-halfword
vectors cover all immediate encodings crossed with all halfword edge
pairs, all 65,536 halfword patterns in both roles under eight varied
immediates, all register identities and both alias partitions. Complete
GPR/FPSCR/PC/LS state is checked after zero budget, step and bounded run;
neighboring unsupported opcode `0x17000102` refuses atomically. Release and ASan/UBSan pass.

The pinned original public ALU ELF produces 55,041 records / 3,477,453
bytes exact against both modern and historical references (+252 records,
+14,427 bytes over 0.81). The observer independently verifies all 84
actual ANDHI instructions including complete GPR, FPSCR, local-store,
mailbox and host state. The same 256KiB fixed current sink and 4MiB
cumulative cap yield 26 explicit drains totaling 3,408,219 bytes and a
69,234-byte committed tail. Aggregate SHA256
`7173f7f70b72a3e1e93815e2b153302228deab6bd797bdddfb74630b1075b5e2`.
Next genuine unsupported opcode `0x05404102` at PC `0x6734` after
8,361,880 retired instructions; atomic repeated refusal is verified.
Prior 0.81 checkpoint independently verified 54,789 records / 3,463,026
bytes and natural ANDHI refusal at PC `0x5684` with 8,334,052 retired.
No external ELF/reference included, no guest exit, PS3 frame, commercial
game or gameplay FPS claim.

```sh
make test-spu-andhi-082
make build/inspect_public_spu_andhi_082
python3 -B tools/verify_public_spu_andhi_082.py build/inspect_public_spu_andhi_082 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```
