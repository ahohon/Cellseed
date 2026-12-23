# SPU ORX: reduce four words to one

Primary IBM *SPU Instruction Set Architecture*, v1.2, January 27 2007,
pages 19 and 107: https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=107

`orx` is an RR-form instruction (opcode `00111110000`); the unused
seven-bit field must be zero in this strict model. The preferred word
receives the bitwise OR across four source words; other destination
words are cleared. Source/target aliasing is safe. FPSCR and local
store remain unchanged. The direct oracle independently counts bit
presence rather than invoking the production OR reduction: 82,944
accepted four-word vectors cover every lane-presence partition at each
bit, all source/target identities and aliases, and all 65,536 halfword
patterns. 32,512 nonzero reserved-field cases refuse atomically. Both
step/run and zero-budget state checks cover GPR/FPSCR/PC/LS; Release and
ASan/UBSan pass.

The pinned original public ALU ELF produces 53,445 records / 3,383,793
bytes exact against both modern and historical references (+462 records,
+27,153 bytes). The observer independently verifies 21 actual ORX
instructions including full GPR, FPSCR, local-store, mailbox and host
state. Twenty-five explicit drains total 3,277,108 bytes with 106,685
committed tail bytes; the 256KiB fixed current sink and 4MiB cumulative
cap are unchanged. Aggregate SHA256
`f0817815a1538018626064c480c23d482f577d50b5501394b8d005410033fc5b`.
Next genuine unsupported opcode is NAND `0x19208182` at PC `0x4fa4`,
after 8,155,966 retired instructions. The prior 0.78 exact natural
boundary was ORX at PC `0x4be0` (52,983 records / 3,356,640 bytes).
A separately linked 0.78 CPU object replays that exact original stop
and SHA256 `f55d95418b854e71655ef45a26799bdf45df7711e322b6d67c3960b0fdeda3fa`.
An older observer linked to the new CPU naturally progresses rather than
pretending to retain the old unsupported opcode.
No guest exit, PS3 frame, commercial game or gameplay FPS claim. No
external ELF/reference included.

```sh
make test-spu-orx-079
make build/inspect_public_spu_orx_079
python3 -B tools/verify_public_spu_orx_079.py build/inspect_public_spu_orx_079 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```
