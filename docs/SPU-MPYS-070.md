# SPU MPYS (multiply and shift right)

Primary ISA: IBM *SPU Instruction Set Architecture*, v1.2 (27 January 2007),
p.78 (required instruction v1.0, RR encoding 01111000111).
https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf

For each of four independent 32-bit words, interpret the low 16 bits of
RA and RB as signed integers. Multiply them, then take the product's high
16-bit field and sign-extend it to 32 bits. The upper 16 input bits do not
participate. Stage all four output lanes before committing, including aliases.
No FPSCR or local-store change.

Production uses modulo-32-bit unsigned product bits and explicit sign
extension. An independent signed-wide oracle computes the same selected
high field by mathematical floor division (not implementation-defined
signed shift). 176,384 independent vectors execute both step and bounded
run, exhaustive low-half bit patterns in both source roles in each lane,
all signed edge pairs, ignored upper-half noise, all register identities/
alias partitions, deterministic randomized inputs, complete register/PC/
FPSCR/local store and zero-budget refusal checks. The pre-existing multiply suite keeps three
neighboring unsupported encoding controls, replacing its now-supported
MPYS negative with the unsupported adjacent 0x3c8 encoding.

The unchanged pinned actual public ALU completes 31,311 records / 1,986,264
bytes, exact to both independently pinned modern and 2014 PS3-derived
references (+441 records /26,019 bytes). All441 actual MPYS instructions
are independently checked with full architectural and host-mailbox state.
15 settled explicit drains total 1,966,263 bytes; retained tail 20,001.
Natural next actual unsupported opcode 0x78c08182 at PC 0x19fc after
4,800,259 retired instructions, before the 2 MiB hard cap, no guest exit.
Aggregate SHA256 d21e00332f2b4ba8fa0de3e376cec5293c5a81c8c9b195ce32a5518e6ae10e95.

The prior 069 exact 30,870-record /1,960,245-byte prefix remains an
explicit caller-count replay ending before newly supported MPYS, not a
claim that the newly implemented instruction is still unsupported.
The older 068 1 MiB cumulative capacity proof remains unchanged.
No changes to previous caps, ordinary CLI or guest-owned environment;
no guest executable/reference is bundled.

```sh
make test-spu-mpys-070
make build/inspect_public_spu_mpys_070
python3 -B tools/verify_public_spu_mpys_070.py     build/inspect_public_spu_mpys_070 alu /path/to/ALU.elf     /path/to/modern.expected /path/to/historical.expected
```
