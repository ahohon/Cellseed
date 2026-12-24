#!/usr/bin/env python3
"""Verify actual strict CGX progression using the fixed 4MiB cumulative observer."""
from verify_public_spu_sfx_068 import main

STOPS = {'alu': 'completed=55967 retired=8474186 bytes=3531278 drained=3408219 chunks=26 tail_bytes=123059 special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=9261 reserved_addx=8379 sfh=441 sfx=9261 reserved_sfx=8379 mpys=441 mpyhh=441 mpyhha=9261 mpyhhu=441 mpyhhau=9261 ahi=84 sfhi=84 orx=21 nand=441 eqv=441 andhi=84 orhi=84 xorhi=84 cgx=2 bare_decimal=336 bare_negative=84 bare_positive=168 bare_zero=84 pc=0x8a00 boundary=unsupported-instruction blocked_opcode=0x6840c202 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000000,00000000,00000000,00000000 blocker_dest=00000002,00000000,00000002,00000000'}

if __name__ == '__main__':
    main(capacity=4194304, call_limit=72000, stops=STOPS, description=__doc__, extra_first_meta=' mpys=0 mpyhh=0 mpyhha=0 mpyhhu=0 mpyhhau=0 ahi=0 sfhi=0 orx=0 nand=0 eqv=0 andhi=0 orhi=0 xorhi=0 cgx=0 bare_decimal=0 bare_negative=0 bare_positive=0 bare_zero=0')
