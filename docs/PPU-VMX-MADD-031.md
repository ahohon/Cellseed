# PPU VMX integer multiply-add/sum

Power ISA v2.03 Book I section 5.9.1.4 (pp.163–166):
VA-form VMHADDSHS (32), VMHRADDSHS (33), VMLADDUHM (34), VMSUMUBM (36),
VMSUMMBM (37), VMSUMUHM (38), VMSUMUHS (39), VMSUMSHM (40), VMSUMSHS (41).
The selector is only the low six bits; VRC occupies bits 21:25 (Power numbering).
Capture all source vectors before updating destination, including when VRT equals VRC.
Signed high product uses floor division by 32768, rounded variant first adds 16384;
then add signed halfword and clamp once. Multiply-sums accumulate exactly in signed
64-bit intermediates without overflow before final modulo or saturation.
Saturation sets VSCR.SAT sticky; other state (including VSCR.NJ, CR and memory)
is untouched. No host floating point, no approximation or syscall emulation.

Independent bit-walk oracle, shift-add multiplication, floor division, full-state
and memory comparison through step and run. 36,864 states (all nine operations;
all VRC registers, destination/source aliases, seeded corner and random vectors).
Natural preceding VPU blocker: opcode 0x100d0820 at PC 0x14c48 (VMHADDSHS).
