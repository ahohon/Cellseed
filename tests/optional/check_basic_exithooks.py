"""Reproduce the two genuine registration transitions on the pinned public binary."""
import argparse
import hashlib
from pathlib import Path
import subprocess
p=argparse.ArgumentParser(description=__doc__);p.add_argument('emulator',type=Path);p.add_argument('elf',type=Path)
a=p.parse_args()
if a.elf.stat().st_size!=89100 or hashlib.sha256(a.elf.read_bytes()).hexdigest()!='0151db76af99c9c90973f34c92ec38fb079307c0fb2c2a205b3ec3bf78396b4d':
    raise SystemExit('wrong public fixture')
for budget,pc,calls,hooks in [(2633,0x1ff0028,12,0),(2634,0x1ff002c,13,1),(2646,0x1ff0088,13,1),(2647,0x1ff008c,14,2),(2648,0x104c0,14,2)]:
    r=subprocess.run([str(a.emulator.resolve()),'--lv2-cell-thread',str(a.elf),str(budget)],capture_output=True,text=True,timeout=10)
    lines=r.stdout.splitlines()
    expected=[f'stop=budget pc={pc:#x} opcode=0x00000000 retired={budget}',f'prx.calls={calls}','ppu.main_tls_initialized=1']
    if hooks:expected.append('prx.atexitspawn.descriptor=0x20080')
    if hooks==2:expected.append('prx.at_Exitspawn.descriptor=0x20078')
    if r.returncode!=1 or any(x not in lines for x in expected) or sum('.descriptor=' in x for x in lines)!=hooks:
        raise SystemExit(r.stdout+r.stderr)
    print(f'{budget}: pc={pc:#x} calls={calls} real_guest_hooks={hooks}')
