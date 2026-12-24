# SPU CNTB

The IBM [SPU ISA v1.2, p.84](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=84) specifies sixteen independent byte population counts. The implementation uses unsigned bit-counting, leaves floating/status and local store untouched, and refuses nonzero reserved encoding fields atomically.

`make test-spu-cntb-086` exercises all 256 input byte values in all byte positions, independent neighbor values, all 16,384 source/target register identities and all nonzero reserved fields with alias/nonalias. Each vector independently checks the complete architectural state for step, one-instruction run and zero-budget run. An integer bit-by-bit oracle does not use host popcount.

The pinned public SPU ALU conformance ELF has CNTB at PC `0x91a0`, opcode `0x56800102`. An optional observer executes the actual, unchanged fragment at `0x9104` with an explicitly initialized private stack and original input-table index, then the actual CNTB and following store. This is a separate fragment witness (not continuation through the prior natural reserved CGX stop). Before the change the fragment naturally refused CNTB after 39 retired instructions. After the change all 21 cases retire 41 instructions and match the exact CNTB output lines in both independently pinned public references. No main-loop continuation or process exit is claimed.

Run `tools/verify_public_spu_cntb_fragment.py` using the rebuilt observer, a separately built baseline observer linked against the previous unchanged core, and the original external ELF/current/historical references. The source verifier pins each SHA, tests the atomic baseline refusal, checks the actual concrete output, and rejects deliberately incorrect output.
