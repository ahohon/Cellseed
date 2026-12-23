# SPU subtract from halfword (SFH)

IBM [SPU ISA v1.2 p62](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=62) defines SFH RR opcode 0x048: each of eight independent 16-bit slots computes RB minus RA modulo 2^16, with no overflow or carry detection. Subtraction is independent per halfword, including the two halfwords within a 32-bit lane, no inter-halfword borrow, no flags or special-register changes. Source and target aliases use pre-instruction state; all halfwords are staged before writing destination. No guessed guest output or platform shortcut.

Independent oracle: 161312 eight-halfword vectors, all accepted, every 16-bit bit pattern in both source roles in each slot, neighboring edge patterns, all 128 identities, source/target aliases, deterministic random whole words, complete GPR/FPSCR/PC/retirement/LS, step and run(1), zero budget. The production implementation uses explicit 16-bit truncation; the oracle independently computes signed difference modulo 65536.

The unchanged public ALU ELF under the existing separate experimental ADDX LSB-only profile and explicit settled 1MiB cumulative drain advances 10143→11025 completed records, exact **696780/696780 bytes** against both modern and historical 2014 reference (+882 records/+52038 bytes). Actual 441 SFH instructions independently observed full state, followed by pre-existing SF word group; all prior actual 9261 ADDX instances still checked. Five settled chunks 655421 bytes, committed tail 41359. Actual next true unsupported guest code: 1678333 retired, PC 0x0d68, opcode 0x6820c202 SFX r2,r4,r3; old RT and both sources all zero words. Retry nonretiring, exact state unchanged, no SFX output or response. No guest exit.

The earlier 0.65 ALU proof is replayed with explicit caller record limit 10143, 1560999 retired at return PC0x16d98 and same exact644742 bytes, rather than falsely claiming SFH remains unsupported. FPU 0.65 explicit cumulative-cap run remains unchanged: contiguous8270/522020 exact, all16490 concrete records/1048100 bytes exact, seven historical missing records unverified. Prior default/selected capacity profiles unchanged. Reference data externally authenticated and compared per chunk, never supplied to runtime. No full diagnostic, PPE runtime or gameplay claim.

```
make test-spu-sfh-066 build/inspect_public_spu_sfh_066 build/inspect_public_spu_printf_drain_065
python tools/verify_public_spu_sfh_066.py build/inspect_public_spu_sfh_066 alu /path/to/spu_alu.spu.elf /path/to/_spu_alu.expected /path/to/2014-original-alu.expected
```
