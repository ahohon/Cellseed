#!/usr/bin/env python3
"""Verify sequential owned printf events on authentic, pinned diagnostics."""
import argparse
import hashlib
from pathlib import Path
import subprocess

from verify_public_spu_printf_event_053 import PIN

# Pinned natural stops for independently replayed scenarios.
RUNS = {
    'alu': {
        1: (1, 189, '16d98', 'call-limit', '0', '00000000,00000000,00000000,00000000'),
        32: (32, 4299, '16d98', 'call-limit', '0', '00000000,00000000,00000000,00000000'),
        139: (138, 18508, '16d84', 'sink-capacity', '0', '00000000,00000000,00000000,00000000'),
    },
    'fpu': {
        1: (1, 280, '41d8', 'call-limit', '0', '00000000,00000000,00000000,00000000'),
        32: (18, 2601, '408', 'unsupported-instruction', '77000107', '7fffffff,7fffffff,00000000,00000000'),
        139: (18, 2601, '408', 'unsupported-instruction', '77000107', '7fffffff,7fffffff,00000000,00000000'),
    },
}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('observer', type=Path)
    parser.add_argument('old_observer', type=Path)
    parser.add_argument('mode', choices=PIN)
    parser.add_argument('elf', type=Path)
    parser.add_argument('reference', type=Path)
    args = parser.parse_args()
    size, elf_sha, ref_sha, old_count, old_pc = PIN[args.mode]
    original, reference = args.elf.read_bytes(), args.reference.read_bytes()
    if len(original) != size or hashlib.sha256(original).hexdigest() != elf_sha or hashlib.sha256(reference).hexdigest() != ref_sha:
        raise ValueError('external fixture identity mismatch')
    lines = reference.splitlines(keepends=True)
    def run(observer, *extra):
        r = subprocess.run([str(observer), args.mode, str(args.elf), *extra], capture_output=True, text=True, timeout=180)
        if args.elf.read_bytes() != original or args.reference.read_bytes() != reference:
            raise ValueError('external fixtures changed')
        return r
    old = run(args.old_observer)
    first = lines[0]
    if old.returncode or old.stderr or old.stdout != f'retired={old_count} return={len(first)} pc=0x{old_pc} output_hex={first.hex()}\n':
        raise ValueError('old single call behavior changed')
    print(f'{args.mode}: original SHA256={elf_sha}; reference SHA256={ref_sha}; old 1-call exact unchanged')
    for requested, oracle in RUNS[args.mode].items():
        completed, retired, pc, boundary, opcode, blocker = oracle
        prefix = b''.join(lines[:completed])
        metadata = f'completed={completed} retired={retired} bytes={len(prefix)} pc=0x{pc} boundary={boundary} blocked_opcode=0x{opcode} blocker_input={blocker}'
        r = run(args.observer, str(requested))
        if r.returncode or r.stderr or r.stdout != f'{metadata} output_hex={prefix.hex()}\n':
            raise ValueError(f'actual sequential prefix mismatch on {args.mode}/{requested}, return={r.returncode}, stderr={r.stderr}')
        # A negative external oracle is never an observer or guest input.
        wrong = bytes([prefix[0] ^ 1]) + prefix[1:]
        if r.stdout == f'{metadata} output_hex={wrong.hex()}\n':
            raise ValueError('negative verifier accepted wrong bytes')
        print(f'requested={requested} {metadata}; exact {len(prefix)}/{len(prefix)} bytes; full-state and negative oracle checks')
    for invalid in ('0','140','-1','1x','99999999999',''):
        r=run(args.observer, invalid)
        if r.returncode!=1 or r.stdout or r.stderr.strip()!='call count outside 1..139':
            raise ValueError('invalid bound accepted')
    print('invalid bounds rejected; input files unchanged; bounded diagnostic only, never full guest exit')

if __name__ == '__main__':
    main()
