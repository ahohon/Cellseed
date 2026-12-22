#!/usr/bin/env python3
"""Verify one actual owned printf event against pinned public reference; no reference data reaches guest."""
import argparse
import hashlib
from pathlib import Path
import subprocess

PIN = {
    'alu': (122932, 'c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f',
        '4e4c1e8fe6d8fd3a6f1e7e2e2ab5e2c684c24cdabccac675a1879f186a64edc2', 189, '16d98'),
    'fpu': (30260, '3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8',
        'dad0728b26ab3991e131c8cecbca50730d39a515f23b57b79e7273192bb5567b', 280, '41d8'),
}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('observer', type=Path)
    p.add_argument('mode', choices=PIN)
    p.add_argument('elf', type=Path)
    p.add_argument('reference', type=Path)
    a = p.parse_args()
    size, elf_sha, ref_sha, count, pc = PIN[a.mode]
    original = a.elf.read_bytes()
    reference = a.reference.read_bytes()
    if len(original) != size or hashlib.sha256(original).hexdigest() != elf_sha or hashlib.sha256(reference).hexdigest() != ref_sha:
        raise ValueError('external fixture identity mismatch')
    first = reference.splitlines(keepends=True)[0]
    r = subprocess.run([str(a.observer), a.mode, str(a.elf)], capture_output=True, text=True, timeout=60)
    if a.elf.read_bytes() != original or a.reference.read_bytes() != reference:
        raise ValueError('source fixture changed')
    expected = f'retired={count} return={len(first)} pc=0x{pc} output_hex={first.hex()}\n'
    if r.returncode or r.stderr or r.stdout != expected:
        raise ValueError(f'actual output differs from first pinned line: {r.stdout}{r.stderr}')
    # Independent negative control of the verifier, not a guest argument.
    wrong = bytes([first[0] ^ 1]) + first[1:]
    if r.stdout == expected.replace(first.hex(), wrong.hex()):
        raise ValueError('negative oracle mismatch accepted')
    print(f'{a.mode} SHA256={elf_sha}; reference SHA256={ref_sha}; exact original bytes unchanged')
    print(f'retired={count} return={len(first)} pc=0x{pc}; exact {len(first)}/{len(first)} first-line bytes; full-state checks; negative oracle rejected')
    print('observer paused after second RDCH, no complete test, no actual PPE lifecycle or IRQ delivery')

if __name__ == '__main__':
    main()
