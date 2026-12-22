# Experimental ADDX low-bit compatibility policy

IBM [SPU ISA v1.2 p66](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=66) defines each ADDX word as RA + RB + least significant bit of the old RT word, modulo 2^32, with other RT input bits reserved and expected zero. Strict default 0.59 therefore refuses nonzero reserved carry bits. It remains unchanged.

A distinct, caller-selected `SpuAddxCarryProfile::low_bit_only_experimental` compatibility policy computes the architecturally described LSB formula even when the upper input bits are nonzero. No other instruction policy changes and no guest can enable this profile. It is an experimental compatibility choice, not a normative claim for reserved encodings on all implementations.

Historical primary public test provenance: [ps3autotests commit a3c7bf2fe6b637552fdbed1a6a1262bbc5871377](https://github.com/RPCS3/ps3autotests/commit/a3c7bf2fe6b637552fdbed1a6a1262bbc5871377) introduced ALU/FPU expected files on April 10, 2014, describing missing entries due to a printing problem from PS3. The original ALU expected file SHA256 is cb283adb4fdf3f02bf397a661adb5ed82411a2586f4a308e663d3bad7b864d91. The first 1111 lines, including ADDX inputs with reserved upper bits set, are byte-identical to the current pinned ALU expected reference SHA256 4e4c1e8fe6d8fd3a6f1e7e2e2ab5e2c684c24cdabccac675a1879f186a64edc2 and contain no missing '?' entries. The actual verified behavior is a match to those PS3-derived public reference vectors, not physical hardware measurement of every reserved input.

Independent oracle: 34208 four-lane vectors accepted under explicit low-bit policy, 83968 nonzero reserved carry lanes exercised; all 128 register identities, source/target aliases, all 16 valid carry masks, each reserved bit/lane and deterministic random full carry words, complete GPR/FPSCR/PC/retirement/LS and step/run(1). The old strict 34208-vector test separately remains 23573 accepted and 10635 atomic refusals.

The unchanged ALU original with the previously explicit 64 KiB owned printf service now advances to 1092 emitted records and exact 65478/65478 bytes against both independently authenticated historical and current references (+208 records/+13312 bytes versus strict 884/52166). The witness verifies 211 actual ADDX instructions including 190 using nonzero reserved upper input bits, with exact GPR/FPSCR/LS/host RAM/M state checks. One executed ADDX belongs to the pending next guest call; its record is not output. Natural stop: 150144 retired, PC 0x16d84 DSYNC channel 28, next 64-byte record would exceed the finite 65536-byte sink. Repeated refusal atomic, no 1093rd response or new output. No later unsupported opcode is claimed, no guest exit, no full diagnostic, no gameplay claim.

Strict observer still ends at 884 records/52166 bytes with old RT={2,0,2,0}. One-call replay unchanged. The external reference files are used only by the independent verifier, never supplied to runtime or copied into the package.

```
make test-spu-addx-carry-060 test-spu-addx-059 build/inspect_public_spu_addx_carry_060 build/inspect_public_spu_addx_059
python tools/verify_public_spu_addx_carry_060.py build/inspect_public_spu_addx_carry_060 build/inspect_public_spu_addx_059 /path/to/spu_alu.spu.elf /path/to/_spu_alu.expected /path/to/2014-original-alu.expected
```
