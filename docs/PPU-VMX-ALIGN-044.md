# PPU VMX alignment masks LVSL/LVSR

Power ISA v2.03 Book I section 5.7, p.143
(https://powerpc.dev/general/PowerISA_203_Final_Public.pdf).
LVSL (primary 31 XO6) and LVSR (XO38) form a permute-control vector,
not a storage read. The effective address is (RA|0)+RB, modulo 64
bits. Let sh be the low four address bits. LVSL produces byte
selectors sh through sh+15; LVSR selects 16-sh through 31-sh.
No guest memory access, address protection check or alignment fault:
even null/unmapped/high addresses calculate masks. Reserved final
encoding bit rejected, all other registers and status unchanged.

Independent test: 65,536 complete-state+memory step/run cases, all
32*32 RA/RB combinations, every alignment, wraparound and high
addresses, RA=0 versus RB=0, 32,768 reserved-bit negatives. Oracle
uses a 32-byte selector array and independent explicit right-window
start table. Memory remains unchanged for both valid and rejected
instructions.

## Independent PSL1GHT code proof

Original Sony Computer Entertainment BSD-style licensed vector math
PSL1GHT revision 8ea6e42bc53f8f019c0254b517e7eacec885790a:
https://github.com/ps3dev/PSL1GHT/blob/8ea6e42bc53f8f019c0254b517e7eacec885790a/common/vectormath/ppu/c/vec_aos.h

Pinned source header SHA256:
0b0ae4bc0ad110469f9ce41269a7de69f5d1a8d455933490abdd7e2f38b3be68

Verifier extracts unchanged _vmathVfInsert dynamic-slot helper and
_vmathVuiSplatScalar (with adjacent _vmathVfSplatScalar and original
copyright notice), adds only vector typedefs and wrapper. Zig/LLVM
0.14.1 classic VMX target (-mcpu=970, no VSX), big-endian PPC64 ELFv2.
The compiler naturally emits LVSR for dynamic mask generation, LVSL
for scalar-to-vector splat from stack. Harness stack scratch is guest
memory in .data, not GameOS startup. Oracle uses raw 32-bit lane
assignment and replication (not floating-point arithmetic), 256
vectors each including signed zero, NaN and infinity bit patterns.

Pinned compiled ELF and reference assembly SHA256:
- insert ELF d01939776044e967f20ec24db7b4462b5f1450d107a2752bd82dbb3141e094ba
- insert reference 3a4cbd67d131e675855f0b2929c375c351ad9a320b684e9952f3734b9f3e92ee
- splat ELF ad2e71e80f3bdf828c74eae30cf83e9e6217bdf46176a7155e88e77931818aec
- splat reference 5d8d75b1df406e16beadae0c95a51a475beab640c67347cfc17c18399359cae4

Run:
python3 tools/verify_psl1ght_align_044.py build/cellseed /path/vec_aos.h --zig /path/zig --baseline /path/previous/cellseed

Insert baseline 0.43 stops LVSR opcode 0x7c80304c PC 0x100a0 after
21 instructions. Candidate executes 9,480 instructions to raw sc
r3=0, 1,024/1,024 exact raw lanes. Negative control reports r3=128
after 4,739 instructions. Splat baseline stops LVSL opcode 0x7c60180c
PC 0x10090 after 17 instructions; candidate 6,922 instructions,
r3=0, 1,024/1,024 exact raw lanes. Negative control reports r3=128
after 3,461 instructions. Each control corrupts one expected bit
in case 128. No external source header or compiled guest bundled.
Raw --elf boundary is not guest exit, GameOS, or gameplay.
