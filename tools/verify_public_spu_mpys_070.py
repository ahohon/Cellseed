#!/usr/bin/env python3
"""Verify actual MPYS progression, preserving the fixed 2MiB cumulative observer."""
from verify_public_spu_sfx_068 import main

# 071 implements the previously unsupported instruction. Preserve the exact
# historical 070 byte prefix with an explicit caller bound before MPYHH.
STOPS = {'alu': 'completed=31311 retired=4800162 bytes=1986264 drained=1966263 chunks=15 tail_bytes=20001 special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=9261 reserved_addx=8379 sfh=441 sfx=9261 reserved_sfx=8379 mpys=441 pc=0x16d98 boundary=call-limit blocked_opcode=0x0 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000000,00000000,00000000,00000000 blocker_dest=00000000,00000000,00000000,00000000'}

if __name__ == '__main__':
    main(capacity=2097152, call_limit=36000, stops=STOPS, description=__doc__, extra_first_meta=' mpys=0', replay_count=31311)
