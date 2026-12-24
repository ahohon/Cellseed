# SPU XORHI: halfword exclusive OR immediate

Primary IBM *SPU Instruction Set Architecture*, v1.2, January 27 2007,
page 110: https://arcb.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=110

Required v1.0, RI10 prefix `01000101`. Sign-extend I10 to sixteen bits,
then independently XOR each of the eight source halfwords with that
mask. All 1024 immediate encodings are valid. Source/target aliasing is
safe; FPSCR/local store remain unchanged. The direct oracle independently
enumerates the differing source and replicated immediate bits:
1,048,576 eight-halfword vectors cover every immediate with all
halfword edge pairs, every possible halfword in both positions under
eight varied immediates, all register identities and both alias
partitions. Complete GPR/FPSCR/PC/LS state is verified after zero budget,
step and bounded run. Neighboring unimplemented `0x47000102` refuses
atomically. Release and ASan/UBSan with leak detection disabled pass.

The pinned original public ALU ELF produces 55,965 records / 3,531,150
bytes identical to both modern and historical references (+672 records,
+39,270 bytes over 0.83). The observer independently verifies all 84
actual XORHI instructions, including complete GPR, FPSCR, local-store,
mailbox and host state. The same 256KiB fixed current sink and 4MiB
cumulative cap yield 26 explicit drains totaling 3,408,219 bytes and a
122,931-byte committed tail. Aggregate SHA256
`165fe210e0bd25a637493dde7cf66de9968d1f13e6598e44b91b81f4acf2f567`.
Next genuine unsupported opcode `0x6840c202` at PC `0x8a00` after
8,473,876 retired instructions; repeated atomic refusal is verified.
Prior exact original 0.83 replay verifies 55,293 records / 3,491,880
bytes and natural XORHI refusal at PC `0x77e4` with 8,389,708 retired.
Existing opt-in experimental ADDX/SFX carry profiles remain explicit;
strict default unchanged. No external ELF/reference included, no guest
exit, PS3 frame, commercial game or gameplay FPS claim.

```sh
make test-spu-xorhi-084
make build/inspect_public_spu_xorhi_084
python3 -B tools/verify_public_spu_xorhi_084.py build/inspect_public_spu_xorhi_084 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```
