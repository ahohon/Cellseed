#!/usr/bin/env python3
"""Verify actual ORX progression using the fixed 4MiB cumulative observer."""
from verify_public_spu_sfx_068 import main

STOPS = {'alu': 'completed=53445 retired=8155966 bytes=3383793 drained=3277108 chunks=25 tail_bytes=106685 special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=9261 reserved_addx=8379 sfh=441 sfx=9261 reserved_sfx=8379 mpys=441 mpyhh=441 mpyhha=9261 mpyhhu=441 mpyhhau=9261 ahi=84 sfhi=84 orx=21 bare_decimal=336 bare_negative=84 bare_positive=168 bare_zero=84 pc=0x4fa4 boundary=unsupported-instruction blocked_opcode=0x19208182 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000000,00000000,00000000,00000000 blocker_dest=00000000,00000000,00000000,00000000'}

if __name__ == '__main__':
    main(capacity=4194304, call_limit=72000, stops=STOPS, description=__doc__, extra_first_meta=' mpys=0 mpyhh=0 mpyhha=0 mpyhhu=0 mpyhhau=0 ahi=0 sfhi=0 orx=0 bare_decimal=0 bare_negative=0 bare_positive=0 bare_zero=0')
