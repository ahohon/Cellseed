# PPU VMX floating-point extrema and comparison

Power ISA v2.03 Book I sections 5.6.1–5.6.2 and 5.10.2/5.10.4,
pp.136–138,185,189–190 (https://powerpc.dev/general/PowerISA_203_Final_Public.pdf).
VMAXFP/VMINFP, VCMPEQFP, VCMPGEFP, VCMPGTFP, VCMPBFP with both Rc
forms. Raw IEEE binary32 numerical ordering, signed zeros equal;
min chooses negative zero and max positive zero in mixed zero cases.
NaN source priority VRA then VRB with quiet payload for min/max;
unordered ordinary compares return all-zero lane; unordered bounds
returns 0xc0000000. Bounds checks x <= y and x >= -y independently.
CR6 record ordinary compares all true=8, all false=2, mixed=0;
bounds record all in bounds=2, otherwise=0. NJ flushes signed
denormal input to signed zero. All source vectors captured before
updates. No guest memory, FPSCR or VSCR mutation; no host FP in runtime.

Independent tests: 81,920 full-state+memory step/run cases, all six
operations plus four Rc variants, IEEE host float oracle for defined
numerical comparison, NaN and signed zero exact bits, NJ, CR6,
aliasing and Cartesian edge pairs. Legacy negative test on 966
(now valid VCMPBFP) changed to adjacent reserved low-bit mutation 967,
which must still reject with no changes.

## Authentic library workload proof

PSL1GHT Sony Computer Entertainment libsimdmath, BSD-style licensed
headers, revision 8ea6e42bc53f8f019c0254b517e7eacec885790a:
https://github.com/ps3dev/PSL1GHT/tree/8ea6e42bc53f8f019c0254b517e7eacec885790a/common/libsimdmath/ppu/simdmath

Verifier extracts unchanged _fmaxf4, _fminf4, _fdimf4, and supporting
__vec_splatsf4 function with each copyright notice, only adds a test
wrapper. Source hashes:
- _vec_utils.h f49698c17c996a7debc51e640cde3c67d89a31ca8ec5f331116ea450cb667d89
- _fmaxf4.h f7cac9332001bfe7f292d43fd39bbb6d235fbd20342d26bba1bedc481c9ef4f5
- _fminf4.h 21145d1bd4069bde975d35f1dbc35653b26c628eb616facef4b5e261d80aec10
- _fdimf4.h 085e09770b0d157551b7b898d4c2a87c133652c0b368e7d51f482520f1db8753

Zig/LLVM 0.14.1 classic VMX target (-mcpu=970, no VSX), big-endian
PPC64 ELFv2, generates VMAXFP, VMINFP and VCMPGTFP naturally.
Independent reference Python host binary32 decoding and exact rational
rounding for the positive-difference result. 256*4 pairs, including
the full 27*27 Cartesian edge grid (NaN, NaN payload, signed zeros,
infinities, min/max normal and subnormal, mixed signs) and random
raw values. All three outputs 3072/3072 binary32 words exact.

Compiled ELF SHA256:
cb9ff5d622933f973d83c0e1b92f2b623da2c05c24c6ee8d6951eda676548c56
Reference assembly text SHA256:
6b3a9116ad69c24f40a20e267bce7b5706234ca7acd11e795f1e896d2e6f22d7

Run:
python3 tools/verify_psl1ght_compare_043.py build/cellseed /path/to/headers --zig /path/zig --baseline /path/previous/cellseed

Baseline 0.42 unsupported VMAXFP opcode 0x10421c0a PC 0x100bc,
15 guest instructions. Candidate executes 13,320 instructions to
raw sc r3=0 with all 3,072 words matched. A one-bit fault to case 128
expected word is naturally reported as r3=128 after 6,659 instructions.
No external source header or compiled guest distributed in package.
This raw --elf diagnostic is not GameOS startup or guest exit and is
not gameplay evidence. No hardware-dependent estimate modeled.
