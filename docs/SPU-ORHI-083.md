# SPU ORHI: halfword logical OR immediate

Primary IBM *SPU Instruction Set Architecture*, v1.2, January 27 2007,
page 105: https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=105

Required v1.0, RI10 prefix `00000101`. Sign-extend I10 to sixteen
bits, then independently OR each of eight source halfwords with that
mask. Source/target aliasing is safe; FPSCR/local store remain unchanged.
The direct oracle enumerates each set source/extended-immediate bit
independently of the production replicated mask: 1,048,576 eight-halfword
vectors cover all immediate encodings crossed with all halfword edge
pairs, all 65,536 halfword patterns in both roles under eight varied
immediates, all register identities and both alias partitions. Complete
GPR/FPSCR/PC/LS state is checked after zero budget, step and bounded run;
neighboring unsupported opcode `0x07000102` refuses atomically. Release
and ASan/UBSan pass.

The pinned original public ALU ELF produces 55,293 records / 3,491,880
bytes exact against both modern and historical references (+252 records,
+14,427 bytes over 0.82). The observer independently verifies all 84
actual ORHI instructions including complete GPR, FPSCR, local-store,
mailbox and host state. The same 256KiB fixed current sink and 4MiB
cumulative cap yield 26 explicit drains totaling 3,408,219 bytes and an
83,661-byte committed tail. Aggregate SHA256
`39cba7b9d651e33f81479727f1cd50ff4464e2a9575038dd04f044fa7efd8584`.
Next genuine unsupported opcode `0x45404102` at PC `0x77e4` after
8,389,708 retired instructions; atomic repeated refusal is verified.
Prior 0.82 checkpoint independently verified 55,041 records / 3,477,453
bytes and natural ORHI refusal at PC `0x6734` with 8,361,880 retired.
No external ELF/reference included, no guest exit, PS3 frame, commercial
game or gameplay FPS claim.

```sh
make test-spu-orhi-083
make build/inspect_public_spu_orhi_083
python3 -B tools/verify_public_spu_orhi_083.py build/inspect_public_spu_orhi_083 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```
