#!/usr/bin/env python3
"""Read-only pinned public SPU ALU progress diagnostic. Not a loader/guest-exit pass."""
import argparse
import hashlib
from pathlib import Path
import subprocess

SHA='c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f'
URL=('https://raw.githubusercontent.com/RPCS3/ps3autotests/'
     'b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/spu_alu/spu_alu.spu.elf')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator',type=Path)
    p.add_argument('elf',type=Path,help=URL)
    p.add_argument('--observer',type=Path)
    p.add_argument('--baseline-observer',type=Path)
    a=p.parse_args()
    elf=a.elf.resolve(strict=True)
    data=elf.read_bytes()
    if len(data)!=122932 or hashlib.sha256(data).hexdigest()!=SHA:
        raise ValueError('public ELF not pinned')
    observer=a.observer or a.emulator.with_name('inspect_public_spu_controls_045'+a.emulator.suffix)
    def run(cmd):
        r=subprocess.run([str(x) for x in cmd],capture_output=True,text=True,timeout=60)
        if elf.read_bytes()!=data:raise ValueError('ELF changed')
        return r
    cli=run([a.emulator,'--spu-elf',elf,'100000'])
    if cli.returncode!=1 or cli.stdout or cli.stderr.strip()!='spu-elf: unsupported section type or attributes (index 18)':
        raise ValueError('production loader boundary changed')
    print('CLI: original ELF still rejected by strict SPUNAME note profile; diagnostic only')
    if a.baseline_observer:
        r=run([a.baseline_observer,elf])
        if r.returncode or r.stderr or r.stdout.strip()!='entry=0xd0 CWD_address=0x3cdb0 prefix=51\nstop=unsupported-instruction pc=0x174 opcode=0x3ec00084 retired=51':
            raise ValueError('baseline state changed')
        print('baseline '+r.stdout.strip().replace('\n','; '))
    r=run([observer,elf])
    expect=('entry=0xd0 CWD_address=0x3cdb0 prefix=51\n'
            'CWD real mask=000102031415161718191a1b1c1d1e1f state=exact local_store=unchanged\n'
            'stop=unsupported-instruction pc=0x1b0 opcode=0x3b810102 retired=72')
    boundary=expect.replace('stop=unsupported-instruction pc=0x1b0', 'boundary pc=0x1b0')
    if r.returncode or r.stderr or r.stdout.strip() not in (expect,boundary):
        raise ValueError('candidate diagnostic changed: '+r.stderr+r.stdout)
    print('candidate '+r.stdout.strip().replace('\n','; '))
    negative=run([observer,elf,'--bad-oracle'])
    if negative.returncode!=1 or negative.stderr.strip()!='CWD real-state oracle mismatch':
        raise ValueError('wrong state oracle not rejected')
    print('negative control rejected; original ELF unchanged; no guest output or exit')
    print('ELF SHA256='+SHA)

if __name__=='__main__':main()
