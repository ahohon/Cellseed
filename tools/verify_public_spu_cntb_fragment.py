#!/usr/bin/env python3
"""Check bounded original ALU CNTB fragment against two pinned public refs."""
import argparse
import hashlib
from pathlib import Path
import subprocess

PIN=('c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f',
     '4e4c1e8fe6d8fd3a6f1e7e2e2ab5e2c684c24cdabccac675a1879f186a64edc2',
     'cb283adb4fdf3f02bf397a661adb5ed82411a2586f4a308e663d3bad7b864d91')
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('observer',type=Path);p.add_argument('baseline',type=Path)
    p.add_argument('elf',type=Path);p.add_argument('reference',type=Path);p.add_argument('historical_reference',type=Path)
    a=p.parse_args()
    files=(a.elf,a.reference,a.historical_reference); original=tuple(f.read_bytes() for f in files)
    if tuple(hashlib.sha256(b).hexdigest() for b in original)!=PIN:raise ValueError('external fixture identity mismatch')
    refs=[b''.join(line for line in raw.splitlines(keepends=True) if line.startswith(b'cntb    ([')) for raw in original[1:]]
    if refs[0]!=refs[1] or len(refs[0].splitlines())!=21:raise ValueError('reference CNTB witness mismatch')
    def run(obs,*extra):
        r=subprocess.run([str(obs),str(a.elf),*extra],capture_output=True,timeout=60)
        if tuple(f.read_bytes() for f in files)!=original:raise ValueError('external fixture changed')
        if r.returncode or r.stderr:raise ValueError(f'actual observer failed: {r.stderr}')
        return r.stdout
    baseline=run(a.baseline,'--expect-refusal')
    if baseline!=b'21 genuine fragment reaches CNTB PC0x91a0 opcode0x56800102 after 39 retired each, atomic unsupported refusal\n':raise ValueError('prior boundary mismatch')
    actual=run(a.observer).replace(b'\r\n',b'\n')
    def verify(data):
        if data!=refs[0] or data!=refs[1]:raise ValueError('actual concrete CNTB differs')
    verify(actual)
    try:verify(bytes([actual[0]^1])+actual[1:])
    except ValueError:pass
    else:raise ValueError('negative verifier accepted wrong bytes')
    print(baseline.decode().strip())
    print(f'21 original fragment executions, 41 instructions each, including actual CNTB and store; {len(actual)} bytes exact both refs, SHA256={hashlib.sha256(actual).hexdigest()}; no continuation past main natural CGX stop, no guest completion')
if __name__=='__main__':main()
