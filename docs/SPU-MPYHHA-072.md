# SPU MPYHHA (multiply high high and add)

Primary ISA: IBM *SPU Instruction Set Architecture*, v1.2 (27 January 2007),
p.80 (required instruction v1.0, RR encoding 01101000110).
https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf

For each of four independent 32-bit words, interpret the upper 16 bits of
RA and RB as signed integers. Multiply them, then add all 32 bits of the
original destination RT and retain the low 32 bits of the sum. The lower
16 input bits do not participate. Stage all four output lanes from original
state before committing, including aliases. No FPSCR or local-store change.

Production uses unsigned shifts and modulo-32-bit sign-extended product
and addition. An independent signed-wide oracle selects high fields by
division and computes mathematical signed multiplication plus the original
unsigned accumulator, then explicitly normalizes modulo 2^32. 176,384
independent vectors execute both step and bounded run with exhaustive upper
half bit patterns in both source roles across each lane, signed edge pairs,
ignored low-half noise, wide accumulator wraparound, all register identities/
alias partitions, deterministic random inputs, full GPR/PC/FPSCR/local-store
and zero-budget checks. Neighboring unsigned MPYHHAU remains an atomic
unsupported encoding and is tested separately.

The unchanged pinned actual public ALU completes 33,078 records / 2,097,147
bytes, exact to both independently pinned modern and 2014 PS3-derived
references (+1,326 records /84,864 bytes). 1,327 actual MPYHHA instructions
are independently checked with full architectural and host-mailbox state.
The last computed MPYHHA cannot commit a printf record due to the explicit
capacity bound; no response or output is fabricated. 15 settled explicit
drains total 1,966,263 bytes; retained tail 130,884. Natural existing
2 MiB hard cumulative cap refusal at PC0x16d84 after 5,065,665 retired
instructions, just 5 bytes of capacity remaining. No guest exit or
full diagnostic completion.
Aggregate SHA256 767579c3d1d1efbfd8e5d5cdafc23f281d2fda1faf1f1c2cbbe29ade0ad5be9d.

The prior 071 exact 31,752-record /2,012,283-byte prefix remains an
explicit caller-count replay ending before newly supported MPYHHA.
The earlier 070 and 069 explicit replays and 068 natural 1 MiB cumulative
capacity proof remain unchanged. No cap widening, ordinary CLI changes or
guest-owned environment changes. No guest executable/reference bundled.

```sh
make test-spu-mpyhha-072
make build/inspect_public_spu_mpyhha_072
python3 -B tools/verify_public_spu_mpyhha_072.py     build/inspect_public_spu_mpyhha_072 alu /path/to/ALU.elf     /path/to/modern.expected /path/to/historical.expected
```

Since 0.75 implements MPYHHAU, the adjacent atomic refusal witness uses
unimplemented 0x34f instead of the newly supported 0x34e. All original
signed multiply-accumulate test vectors remain intact.
