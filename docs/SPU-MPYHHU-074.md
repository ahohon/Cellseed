# SPU MPYHHU (multiply high high unsigned)

Primary ISA: IBM *SPU Instruction Set Architecture*, v1.2 (27 January 2007),
p.81 (required instruction v1.0, RR encoding 01111001110).
https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf

For each of four independent 32-bit words, interpret the upper 16 bits of
RA and RB as unsigned integers. Multiply them and write the full 32-bit
product. The lower 16 input bits do not participate. Stage all four output
lanes before committing, including aliases. No FPSCR or local-store change.

Production uses unsigned shifts and 32-bit product (maximum 0xfffe0001).
An independent unsigned-wide oracle selects high fields by division and
performs 64-bit multiplication. 176,384 independent vectors execute both
step and bounded run with exhaustive upper-half bit patterns in both
source roles, all unsigned edge pairs, ignored lower-half noise, all
register identities / alias partitions, deterministic random inputs,
complete GPR/PC/FPSCR/local-store and zero-budget controls. The neighboring
unsigned-accumulate MPYHHAU remains an atomic unsupported instruction.
The legacy multiply suite keeps all121,856 cases and three adjacent
unsupported encodings, replacing the now-supported MPYHHU negative with
the still-unsupported adjacent 0x3cb encoding.

The unchanged pinned actual public ALU completes 41,454 records / 2,631,006
bytes, exact to both independently pinned modern and 2014 PS3-derived
references (+441 records /26,019 bytes). All441 actual MPYHHU instructions
are independently checked with full architectural and host-mailbox state.
20 settled explicit drains total 2,621,684 bytes; retained tail 9,322.
Natural next actual unsupported opcode 0x69c0c202 at PC0x20e8 after
6,361,267 retired instructions, before the fixed 4MiB hard cap, no guest exit.
Aggregate SHA256 ae6787ddbc551c5a9c251c995608f6b9017820128196b8de75deacbdaa282ed2.

The prior 073 exact 41,013-record /2,604,987-byte prefix remains an
explicit caller-count replay ending before newly supported MPYHHU.
The earlier 072 natural2MiB, 071/070/069 explicit caller history and
068 natural1MiB cap remain unchanged. Current fixed4MiB and 256KiB actual
sink unchanged, no ordinary CLI changes or external executable/reference
bundled.

```sh
make test-spu-mpyhhu-074
make build/inspect_public_spu_mpyhhu_074
python3 -B tools/verify_public_spu_mpyhhu_074.py     build/inspect_public_spu_mpyhhu_074 alu /path/to/ALU.elf     /path/to/modern.expected /path/to/historical.expected
```

With MPYHHAU 0.75 present, the historical 41,454 record prefix is replayed
with an explicit caller limit at PC 0x16d98 (6,361,140 retired), preserving
all output, settled drains, aggregate SHA and 441 actual MPYHHU witnesses.
The 0.74 natural stop noted above is historical, not a current refusal.
The adjacent negative encoding is now 0x34f rather than MPYHHAU.
