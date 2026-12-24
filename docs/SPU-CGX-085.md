# SPU CGX strict carry generation extended

Primary IBM *SPU Instruction Set Architecture*, v1.2, January 27 2007,
page 68: https://arcb.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=68

Required v1.0, RR opcode `01101000010` (`0x342`). Each word adds
unsigned RA + RB + old RT's low bit; the new RT word holds the carry-out
(0 or 1). The other 31 input bits of RT are architecturally reserved.
This strict implementation refuses the whole instruction if any word's
reserved bits are nonzero. Neither the independent experimental ADDX
nor SFX compatibility controls relax CGX; no reserved-input formula is
inferred. All operand alias partitions are safe because target writes
are staged. The independent ripple-carry bit oracle checks 212,224
four-lane vectors: 155,648 valid, 56,576 reserved refusals. It checks all
register identities, five alias partitions, all 16 carry masks, each
reserved bit in every lane, all four ADDX/SFX profile combinations, and
complete GPR/FPSCR/PC/LS state for zero budget, step and bounded run.
Release and ASan/UBSan (leak detection disabled) pass.

The pinned original public ALU image advances two genuine CGX
instructions (+2 records / +128 bytes from the verified XORHI 0.84
boundary). Actual output matches both modern and historical references:
55,967 records / 3,531,278 bytes, 8,474,186 retired. Aggregate SHA256
`e5e0f5fd7aca453ee47ae3d3ab6942d4f9445c46e77d1477339bc03448e722e7`.
The next real stop is CGX again, opcode `0x6840c202` at PC `0x8a00`;
old RT words are `00000002,00000000,00000002,00000000`, with RA and RB
all zero. Repeated refusal preserves all state and actual output. This
is a reserved-input boundary, not a missing implementation for valid
CGX operands. The same fixed 256KiB sink and 4MiB cumulative cap yielded
26 drains totaling 3,408,219 bytes and a 123,059-byte committed tail.
All prior XORHI output remains exact. No external ELF/reference included,
no guest exit, PS3 frame, commercial game or gameplay FPS claim.

```sh
make test-spu-cgx-085
make build/inspect_public_spu_cgx_085
python3 -B tools/verify_public_spu_cgx_085.py build/inspect_public_spu_cgx_085 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```
