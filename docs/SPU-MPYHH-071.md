# SPU MPYHH (multiply high high)

Primary ISA: IBM *SPU Instruction Set Architecture*, v1.2 (27 January 2007),
p.79 (required instruction v1.0, RR encoding 01111000110).
https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf

For each of four independent 32-bit words, interpret the upper 16 bits of
RA and RB as signed integers. Multiply them and write the full 32-bit
product. The lower 16 input bits do not participate. Stage all four output
lanes before committing, including aliases. No FPSCR or local-store change.

Production uses unsigned shift and modulo-32-bit sign-extended product.
An independent signed-wide oracle selects high fields by division and
performs mathematical signed multiplication. 176,384 independent vectors
execute both step and bounded run with exhaustive upper-half bit patterns
in both source roles across each lane, all signed edge pairs, ignored
lower-half noise, all register identities / alias partitions, deterministic
random inputs and full GPR/PC/FPSCR/local-store plus zero-budget controls.
The pre-existing multiply suite keeps all 121,856 cases and three adjacent
unsupported encodings, replacing its now-supported MPYHH negative with
the still-unsupported adjacent 0x3c9 encoding.

The unchanged pinned actual public ALU completes 31,752 records / 2,012,283
bytes, exact to both independently pinned modern and 2014 PS3-derived
references (+441 records /26,019 bytes). All441 actual MPYHH instructions
are independently checked with full architectural and host-mailbox state.
15 settled explicit drains total 1,966,263 bytes; retained tail 46,020.
Natural next actual unsupported opcode 0x68c0c202 at PC 0x1c60 after
4,858,888 retired instructions, before the 2 MiB hard cap, no guest exit.
Aggregate SHA256 601a7650ac823ec523155c1fec732cf4a690bac383e38d370613e6e3c7ed6404.

The prior 070 exact 31,311-record /1,986,264-byte prefix remains an
explicit caller-count replay ending before newly supported MPYHH.
The earlier 069 explicit replay and 068 natural 1 MiB cumulative cap
proof remain unchanged. No cap widening, ordinary CLI changes or
guest-owned environment changes. No guest executable/reference bundled.

```sh
make test-spu-mpyhh-071
make build/inspect_public_spu_mpyhh_071
python3 -B tools/verify_public_spu_mpyhh_071.py     build/inspect_public_spu_mpyhh_071 alu /path/to/ALU.elf     /path/to/modern.expected /path/to/historical.expected
```
