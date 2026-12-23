#!/usr/bin/env python3
"""Verify actual historical AHI format boundary using the fixed 4MiB cumulative observer."""
from verify_public_spu_sfx_068 import main

STOPS = {'alu': 'completed=50715 retired=7805043 bytes=3223710 drained=3146014 chunks=24 tail_bytes=77696 special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=9261 reserved_addx=8379 sfh=441 sfx=9261 reserved_sfx=8379 mpys=441 mpyhh=441 mpyhha=9261 mpyhhu=441 mpyhhau=9261 ahi=1 pc=0x16d84 boundary=historical-format-bound blocked_opcode=0x0 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000000,00000000,00000000,00000000 blocker_dest=00000000,00000000,00000000,00000000 refused_format_hex=6168692020202020285b253032645d2c256429202d3e20253038782025303878202530387820253038780a'}

if __name__ == '__main__':
    main(capacity=4194304, call_limit=72000, stops=STOPS, description=__doc__, extra_first_meta=' mpys=0 mpyhh=0 mpyhha=0 mpyhhu=0 mpyhhau=0 ahi=0')
