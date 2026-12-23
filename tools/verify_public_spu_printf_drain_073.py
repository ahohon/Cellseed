#!/usr/bin/env python3
"""Verify pinned ALU progression using the distinct fixed 4MiB cumulative observer."""
from verify_public_spu_sfx_068 import main

# 074 implements the previously unsupported instruction. Preserve the exact
# historical 073 byte prefix with an explicit caller bound before MPYHHU.
STOPS = {'alu': 'completed=41013 retired=6302532 bytes=2604987 drained=2490555 chunks=19 tail_bytes=114432 special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=9261 reserved_addx=8379 sfh=441 sfx=9261 reserved_sfx=8379 mpys=441 mpyhh=441 mpyhha=9261 pc=0x16d98 boundary=call-limit blocked_opcode=0x0 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000000,00000000,00000000,00000000 blocker_dest=00000000,00000000,00000000,00000000'}

if __name__ == '__main__':
    main(capacity=4194304, call_limit=72000, stops=STOPS, description=__doc__, extra_first_meta=' mpys=0 mpyhh=0 mpyhha=0', replay_count=41013)
