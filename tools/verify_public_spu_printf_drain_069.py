#!/usr/bin/env python3
"""Verify pinned ALU progression using the distinct fixed 2MiB cumulative observer."""
from verify_public_spu_sfx_068 import main

# 070 implements the previously unsupported instruction. Preserve the exact
# historical 069 byte prefix with an explicit caller bound before MPYS.
STOPS = {'alu': 'completed=30870 retired=4741563 bytes=1960245 drained=1835154 chunks=14 tail_bytes=125091 special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=9261 reserved_addx=8379 sfh=441 sfx=9261 reserved_sfx=8379 pc=0x16d98 boundary=call-limit blocked_opcode=0x0 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000000,00000000,00000000,00000000 blocker_dest=00000000,00000000,00000000,00000000'}

if __name__ == '__main__':
    main(capacity=2097152, call_limit=36000, stops=STOPS, description=__doc__, replay_count=30870)
