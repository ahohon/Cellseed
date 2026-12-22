# Strict SPU ADDX, wordwise add with carry

IBM [SPU ISA v1.2, p66](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=66) defines ADDX RR opcode 0x340, four independent 32-bit sums of RA, RB and the least significant bit of the old RT word. It specifically reserves the other 31 bits of each old RT input and states they should be zero. The bounded strict model therefore accepts exactly carry words 0 or 1, adding modulo 2^32, no carry between words, no flags or special-register changes. Source/target aliases use the pre-instruction state. Any nonzero reserved carry bit in any word causes complete nonretiring refusal before writing destination. No assumption about behavior of reserved carry encodings on physical silicon.

Independent four-lane tests: 34208 vectors; 23573 accepted, 10635 atomic refusals. All 128 register identities, distinct/aliased source/destination combinations, all 16 four-lane carry-mask patterns, every reserved bit in every word, unsigned carry/overflow boundaries and randomized values. Complete GPR/FPSCR/PC/retirement/LS, step and run(1), zero-budget. Original source code is not incorporated.

The actual pinned public ALU ELF with the separate explicitly owned 64 KiB printf sink advances from 882 lines/52038 bytes to 884 lines/52166 exact bytes (+128), after two actual ADDX instructions verified independently against full pre/post state. New natural stop: 117665 retired, PC 0x6e8 opcode 0x6800c202 ADDX r2,r4,r3. Both arithmetic sources are zero; actual old carry RT r2={2,0,2,0} uses reserved bits and is deliberately refused atomically. The next guest output is neither assumed nor injected. The public test source enumerates integer values beyond 0/1 in old carry inputs; the strict implementation intentionally does not choose a behavior beyond the documented valid carry range.

Prior 0.58 ALU proof is replayed with an explicit caller limit of 882 complete records, 117228 retired at return PC 0x16d98, the same exact 52038-byte prefix; it is no longer claimed to naturally stop on the previous unsupported valid ADDX. Previous FPU natural boundary and default 8192-byte cap remain unchanged. Actual pinned reference data stays external and is used only by independent verifier. No full diagnostic, PPE runtime or gameplay claim.

```
make test-spu-addx-059 build/inspect_public_spu_addx_059 build/inspect_public_spu_printf_sink_058
python tools/verify_public_spu_addx_059.py build/inspect_public_spu_addx_059 build/inspect_public_spu_printf_sink_058 /path/to/spu_alu.spu.elf /path/to/_spu_alu.expected
```
