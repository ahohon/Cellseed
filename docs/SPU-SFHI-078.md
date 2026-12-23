# SPU SFHI: subtract from halfword immediate

Primary IBM *SPU Instruction Set Architecture* version 1.2, January 27,
2007, page 63. Required v1.0, RI10 prefix 00001101.
https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=63

Subtract each of eight independent 16-bit cells of RA **from** the
sign-extended I10 immediate, retaining only 16 bits per cell (no borrow
between cells). Not RA minus immediate. Stage all words before committing,
including aliases; no FPSCR or local-store side effect. Independent signed
widened modular oracle verifies 1,048,576 eight-halfword vectors, all 1024
immediate encodings crossed with all halfword edge pairs, all 65,536
halfword patterns in both positions under eight varied immediates, all
register identities and both alias partitions. Complete GPR/FPSCR/PC/LS
step/run/zero-budget and adjacent unimplemented opcode 0x0e000102 atomic
refusal covered.

Unchanged pinned public ALU completes 52,983 records / 3,356,640 bytes
exact against both modern and historical PS3-derived references
(+2,100 records / +123,312 bytes). All 84 actual SFHI instructions pass
independent complete GPR/FPSCR/LS/host mailbox state checks. The existing
bare decimal observer additionally witnesses actual SFHI/SFI formats in
this version; cumulative 336 signed decimal witnesses (84 negative,
168 positive, 84 zero), compared to the actual saved guest argument.
25 settled drains total 3,277,108 bytes, 79,532-byte committed tail.
Natural next unsupported instruction ORX opcode 0x3e000102 at PC 0x4be0,
after 8,095,039 retired instructions, before fixed 4MiB cumulative cap.
Aggregate SHA256 f55d95418b854e71655ef45a26799bdf45df7711e322b6d67c3960b0fdeda3fa.
Prior 0.77 explicit replay at PC0x16d98 after 7,823,481 retired exactly
reproduces 50,883 records / 3,233,328 bytes and all historical witnesses,
SHA256 7b14e050471485cc1105599bf907523b7ea82c2518c2fc5141ac5f1208a35e21.
The 256KiB fixed current sink and 4MiB cumulative cap are unchanged.
No external ELF/reference included, no guest exit, PS3 frame, commercial
game or gameplay FPS claim.

```sh
make test-spu-sfhi-078
make build/inspect_public_spu_sfhi_078
python3 -B tools/verify_public_spu_sfhi_078.py build/inspect_public_spu_sfhi_078 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```
