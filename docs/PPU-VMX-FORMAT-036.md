# PPU VMX formatting and authentic PSL1GHT vector-math code

Power ISA v2.03 Book I section 5.8, pp.145–152
(https://powerpc.dev/general/PowerISA_203_Final_Public.pdf):
six splats (byte/halfword/word and signed five-bit immediate equivalents),
eight integer packs (two modulo, unsigned-to-unsigned, signed-to-unsigned
and signed-to-signed saturation at each width), VSEL and VPERM.
All source operands captured before destination writes. Big-endian lane
numbering; upper reserved immediate bits rejected. Saturating packs set
VSCR.SAT sticky only on actual clamp; other instructions leave status
unchanged. VPERM uses low five bits of each selector byte; VSEL selects
each bit independently. No host FP or estimation coefficients.
Independent bit-walk oracle 36,864 states (7,424 reserved encodings),
complete state and memory, aliases, saturated endpoints and random data,
both step and run.

## Independent compiler-generated guest proof

Public source: PSL1GHT Sony Computer Entertainment vector math,
BSD-style license in header, pinned revision
8ea6e42bc53f8f019c0254b517e7eacec885790a:
https://github.com/ps3dev/PSL1GHT/blob/8ea6e42bc53f8f019c0254b517e7eacec885790a/common/vectormath/ppu/c/vec_aos.h

Source SHA256:
0b0ae4bc0ad110469f9ce41269a7de69f5d1a8d455933490abdd7e2f38b3be68

Verifier extracts two unchanged upstream functions
_vmathVfToHalfFloatsUnpacked and _vmath2VfToHalfFloats (with copyright
notice); supplies only vector typedefs and wrapper. Zig/LLVM 0.14.1
builds a big-endian PPC64 ELFv2 with -mcpu=970 classic VMX target
(no VSX; Zig does not expose Cell CPU target). A raw assembly harness
checks 256 vectors of eight half words against independent scalar
reference: deliberate truncation and half-denormal flushing in upstream
routine, not IEEE half-conversion generalization. Every binary32
exponent occurs with both signs, plus varied mantissas and random values.

Immutable ELF SHA256:
f39b13dece6e7efb8191da19cc4163a1d3eac70b33dcb089c08cb73298552940

Reference input/expected assembly text SHA256:
bff205c920912fa4d435c6c42ca4b74964cc2195389abfc2dab4ef080197f257

Run:
python3 tools/verify_psl1ght_half_036.py build/cellseed /path/vec_aos.h --zig /path/zig --baseline /path/previous/cellseed

Unmodified guest on previous implementation stops at VSPLTISW
opcode 0x10f0038c PC 0x10078 after 14 instructions. Candidate naturally
executes VSPLTISW and VPKUWUM and reaches raw syscall boundary after
22,792 instructions, r3=0, 2048/2048 half values match. One-bit corruption
in oracle at case 128 produces raw r3=128 after 11,395 instructions,
showing real guest verification. Both tests run via CLI --elf.
No ordinary GameOS startup or guest exit is claimed; syscall boundary
is the original raw-mode convention, not a Linux/PS3 system call model.
No source header, compiled external guest, or third-party code distributed
in Cellseed. The verifier takes an independently supplied pinned source.

Earlier public CPU surveys: original ps3autotests PPU GPR produces
25,305/25,305 exact **register-result** rows, 2,046,555 TTY bytes, stop
syscall #988 (305,329,344 instructions); whole raw CR context differs from
hardware fixture (only 67-byte raw prefix), not a full pass. Original
PPU FPU emits 129,052 exact TTY bytes before scalar FRES unsupported
(25,401,120 instructions), not a completed guest test. Neither estimate
coefficients nor syscall #988 behavior changed in this delta.
