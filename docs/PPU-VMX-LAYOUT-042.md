# PPU VMX layout and whole-vector shifts

Power ISA v2.03 Book I section 5.8.2 (pp.149–150), section 5.8.6
(pp.153–154), https://powerpc.dev/general/PowerISA_203_Final_Public.pdf.
Six high/low merges interleave byte, halfword, or word lanes from
selected halves in big-endian lane order. VSLDOI concatenates A:B and
takes a 16-byte window (0..15 octets); reserved SHB high bit rejected.
VSLO/VSRO use low 7 bits' octet portion (VRB bits 121:124) and zero-fill.
VSL/VSR shift the entire 128-bit vector by the low three count bits;
when any byte's low three bits disagree, the ISA result is undefined.
The model stops transactionally (model-limit) before any register
write rather than invent a result. Every operation snapshots both
sources; CR, FPSCR, VSCR, and guest memory are unchanged.
Independent MSB-first bit oracle: 45,056 complete-state+memory cases
(2,048 reserved, 2,732 transactional model-limit), step and run,
including all counts, source/destination aliases and noisy count bits.

## Real PSL1GHT library code

Pinned Sony Computer Entertainment BSD-style licensed vector math
PSL1GHT revision 8ea6e42bc53f8f019c0254b517e7eacec885790a:
https://github.com/ps3dev/PSL1GHT/tree/8ea6e42bc53f8f019c0254b517e7eacec885790a/common/vectormath/ppu/c

Verifier extracts unchanged _vmathVfDot3/_vmathVfDot4 and
vmathM4Transpose with copyright notice and minimal vector typedefs.
Zig/LLVM 0.14.1 classic VMX target (-mcpu=970, no VSX) generates two
big-endian PPC64 ELFv2 raw tests. Dot4 checks 256 vectors × four
binary32 lane results with an independent Python Fraction exact
rational oracle mimicking the source's sequence of single roundings.
Transpose checks 256 matrices × sixteen raw binary32 words, including
signed zero, NaN and infinity bit patterns, via pure index transpose.
No external source header or compiled guest distributed in package.

Pinned source header hashes:
- vec_aos.h: 0b0ae4bc0ad110469f9ce41269a7de69f5d1a8d455933490abdd7e2f38b3be68
- mat_aos.h: e80d6c8cda641975553d388d65f901df231d1e569b032e5ff8e77276c0f4ec6d

Pinned compiled ELF and reference assembly text hashes:
- dot ELF ca3d2c298d6047f3c24bf22fc7bbf2a0a9e6dad1857e8f770539382f305a24f0
- dot reference 0114f514a084f4c817b1684813e42844f6bdffc48e1fbd408268f4d970de1374
- transpose ELF b8dde24b5494419d0922e9dd151a1bba375eff50cc57beb01acdeacf02e7eb5c
- transpose reference d4e5b6a4f1e4be0b66e7312b4b641ba2ec50f9934cd35c1f570d593e63a30723

Run:
python3 tools/verify_psl1ght_layout_042.py build/cellseed /path/vec_aos.h /path/mat_aos.h --zig /path/zig --baseline /path/previous/cellseed

Dot baseline (0.40, identical PPU to 0.41): 16 guest instructions,
VSLDOI opcode 0x1063192c PC 0x10080 unsupported. Candidate 7,688
instructions, raw sc r3=0, 1,024/1,024 exact binary32 lanes.
Transpose baseline 20 guest instructions, VMRGHW opcode 0x1082188c
PC 0x100f4 unsupported. Candidate 25,096 instructions, raw sc r3=0,
4,096/4,096 exact raw lanes. Negative controls each change one expected
bit at case 128: dot reports r3=128 after 3,843 instructions, transpose
reports r3=128 after 12,547 instructions. These raw --elf tests do not
perform GameOS startup or guest exit and are not gameplay evidence.
