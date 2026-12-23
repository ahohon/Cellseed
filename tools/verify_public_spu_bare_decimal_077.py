#!/usr/bin/env python3
"""Verify historical bare decimal and AHI prefix replay using the fixed 4MiB cumulative observer."""
from verify_public_spu_sfx_068 import main

STOPS = {'alu': 'completed=50883 retired=7823481 bytes=3233328 drained=3146014 chunks=24 tail_bytes=87314 special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=9261 reserved_addx=8379 sfh=441 sfx=9261 reserved_sfx=8379 mpys=441 mpyhh=441 mpyhha=9261 mpyhhu=441 mpyhhau=9261 ahi=84 bare_decimal=168 bare_negative=42 bare_positive=84 bare_zero=42 pc=0x16d98 boundary=call-limit blocked_opcode=0x0 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000000,00000000,00000000,00000000 blocker_dest=00000000,00000000,00000000,00000000'}

if __name__ == '__main__':
    main(capacity=4194304, call_limit=72000, stops=STOPS, description=__doc__, extra_first_meta=' mpys=0 mpyhh=0 mpyhha=0 mpyhhu=0 mpyhhau=0 ahi=0 bare_decimal=0 bare_negative=0 bare_positive=0 bare_zero=0', replay_count=50883)
