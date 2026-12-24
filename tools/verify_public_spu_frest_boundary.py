#!/usr/bin/env python3
"""Verify the open FPU program through natural FREST refusal (no instruction implementation)."""
from verify_public_spu_printf_drain_065 import main, EXPECTED_GAPS
STOPS={'fpu': 'completed=33396 retired=5171738 bytes=2130084 drained=2097188 chunks=16 tail_bytes=32896 special=36744 signaling=3576 negative_quiet=14892 negative_canonical=2176 negative_signaling=1652 addx=0 reserved_addx=0 pc=0x1118 boundary=unsupported-instruction blocked_opcode=0x37000102 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000ff8,00000000,00000000,00000000 blocker_dest=00000000,00000000,00000000,00000000'}
GAPS={'fpu': EXPECTED_GAPS['fpu']+[19163]}
if __name__=='__main__':
    main(capacity=4194304,call_limit=72000,stops=STOPS,expected_gaps=GAPS,modes=('fpu',),
         final_note='FPU genuine FREST refusal, no hardware coefficient inference')
