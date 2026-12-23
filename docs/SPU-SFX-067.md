# Strict SPU subtract from extended (SFX)

IBM [SPU ISA v1.2 p69](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=69) defines SFX RR opcode 0x341. Each of four independent 32-bit words computes RB minus RA, subtracting an additional 1 if the least significant bit of the old RT word is zero; equivalently RB−RA−(1−carry), modulo 2^32. The other 31 input bits of each old RT word are explicitly reserved and should be zero. The strict implementation accepts carry values 0 or 1 only, stages all lanes before committing, and refuses any nonzero reserved carry bit atomically. No register or flag side effect beyond RT. Source/target aliases use pre-instruction state. The preexisting ADDX-specific experimental low-bit profile **does not** change SFX validation.

Independent signed-wide modulo oracle: 68416 strict four-lane vectors, 47146 accepted and 21270 refused. Runs under both default and explicit ADDX-only opt-in, all 128 identities, distinct/source/destination aliases, all 16 carry patterns, every reserved bit in every lane, signed/unsigned borrow boundaries and random values, complete GPR/FPSCR/PC/retirement/LS, step/run(1) and zero-budget. No inferred behavior from invalid carry encodings.

Actual unchanged public ALU ELF under existing explicit ADDX profile and settled 1MiB cumulative drain advances 11025→11027 records, exact **696908/696908 bytes** against both modern and historical 2014 reference (+128 bytes), two actual SFX instructions independently checked with full pre/post state. New natural stop: 1678643 retired at PC 0x0d68 opcode 0x6820c202 SFX r2,r4,r3. Both arithmetic sources zero, old RT r2={2,0,2,0} uses reserved bits and is atomically refused, repeated retry retires zero, no third SFX output/response. Five explicit drains 655421 bytes, committed tail 41487 bytes, hard cumulative cap unchanged. The public ALU test enumerates old carry values beyond 0/1; strict behavior intentionally does not choose a value for invalid encodings.

Historical 0.66 ALU prefix is now reproduced by explicit caller limit 11025 at 1678206 retired and return PC0x16d98, same exact696780 bytes. It is not claimed to still stop at the previous valid SFX instruction. FPU 0.65 gap-accounting and all prior explicit profiles unchanged. External expected reference not passed to runtime/bundled; independent verifier checks actual chunks and exact bytes. No guest exit, full diagnostic, PPE runtime or gameplay claim.

```
make test-spu-sfx-067 build/inspect_public_spu_sfx_067 build/inspect_public_spu_sfh_066
python tools/verify_public_spu_sfx_067.py build/inspect_public_spu_sfx_067 alu /path/to/spu_alu.spu.elf /path/to/_spu_alu.expected /path/to/2014-original-alu.expected
```
