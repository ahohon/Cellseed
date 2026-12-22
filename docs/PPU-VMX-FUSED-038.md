# PPU VMX exact floating-point arithmetic

Power ISA v2.03 Book I section 5.10.1 (pp.183–184), and sections
5.6.1–5.6.2 (pp.136–138)
(https://powerpc.dev/general/PowerISA_203_Final_Public.pdf).
VADDFP / VSUBFP and VMADDFP / VNMSUBFP use round-to-nearest-even
binary32. Fused operations retain exact product and addend before
their sole rounding. VNMSUBFP negates the rounded subtraction,
including signed zero; source NaN selection is VRA then VRB then VRC
(with original sign/payload, quieted). Invalid non-NaN operations
produce canonical 0x7fc00000. No FPSCR, CR, or VSCR changes.
NJ flushes signed denormal sources and tests exact underflow before
rounding, including a result just below minimum normal which otherwise
rounds up to minimum normal. All four source lanes are captured before
writes, including VRC/VRT alias.

Runtime integer model: 576-bit binary grid with bit zero 2^-298,
covering every finite binary32 product and addend (maximum bit 553).
Accumulate exact sum or magnitude difference using unsigned carry and
borrow; retain sufficient guard/round/sticky bits for one final nearest-
even conversion. No host FP or hardware-dependent estimate coefficient.
The format covers zero, denormal, full exponent range, infinity, NaN,
signed-zero and cancellation semantics.

Independent tests: 65,540 complete-state+memory cases via step/run.
Host IEEE float fma oracle in tests only; double product is exact for
binary32 operands, then error-free TwoSum distinguishes a tiny value
just below the normal boundary, independently validating NJ behavior.
Tests include source/destination aliases, all exponents via seeded
raw patterns, extremes, invalid operations, signs, payloads, and four
focused pre-round underflow cases.

## Public library workload proof

PSL1GHT Sony Computer Entertainment vector math, BSD-style licensed
header, revision 8ea6e42bc53f8f019c0254b517e7eacec885790a:
https://github.com/ps3dev/PSL1GHT/blob/8ea6e42bc53f8f019c0254b517e7eacec885790a/common/vectormath/ppu/c/vec_aos.h

Pinned source SHA256:
0b0ae4bc0ad110469f9ce41269a7de69f5d1a8d455933490abdd7e2f38b3be68

Verifier extracts unchanged _vmathVfCross helper and permutation
constants, preserves copyright, and supplies only original test
typedefs/wrapper. Zig/LLVM 0.14.1 builds big-endian PPC64 ELFv2 with
classic VMX (-mcpu=970, no VSX; Zig lacks Cell-specific target).
Independent Python Fraction oracle computes 256 four-lane vectors,
including 32 equal-input/cancellation cases and exact signed-zero W
lane; rounds first multiply then exactly fused second expression.
No source header, compiled external guest, or third-party code bundled.

Immutable compiled ELF SHA256:
31f4027117b4596bb3f71c4945d0ba5080dc3714cc0c342808e36e08bf8619dd

Reference generated assembly text SHA256:
9fa7136680f48a73cba4912b6ae78b5fa5bd82bceba215bd35b4ade2454b9aaa

Run:
python3 tools/verify_psl1ght_cross_038.py build/cellseed /path/vec_aos.h --zig /path/zig --baseline /path/previous/cellseed

Unmodified guest 0.37 baseline stops on VMADDFP 0x1045102e, PC
0x100ac, after 27 guest instructions. Candidate naturally executes
VMADDFP and VNMSUBFP and reaches raw syscall boundary after 9,736
guest instructions, r3=0, 1024/1024 exact binary32 lanes. Negative
control changes one oracle bit at case 128; guest reports r3=128
after 4,867 instructions. The raw --elf entry point is not a GameOS
process or a game; raw syscall boundary is not guest exit.
