#!/usr/bin/env python3
"""Verify untouched original ELF, natural transitions and absence of GPU frames."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,observer,elf=map(lambda x:Path(x).resolve(),sys.argv[1:4])
mode=sys.argv[4] if len(sys.argv)>4 else "--virtual-video"
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
for profile,observer_mode,stop in (
    ("--lv2-cell-page-gcm-first-segment","--first-segment","prx.unhandled=cellSysutil:0x887572d5"),
    ("--lv2-cell-page-gcm-virtual-video",mode,
      "prx.unhandled=cellGcmSys:0x4ae8d215" if mode=="--virtual-video-merged" else "stop=unsupported-instruction pc=0x11894 opcode=0xc00280ec retired=4090")):
    p=subprocess.run([str(app),profile,str(elf),"12000"],capture_output=True,text=True)
    print(p.stdout,end="",flush=True)
    assert p.returncode==1 and not p.stderr and stop in p.stdout
    subprocess.run([str(observer),str(elf),observer_mode],check=True)
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
