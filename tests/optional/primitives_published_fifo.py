#!/usr/bin/env python3
"""Verify untouched original and actual guest PUT write on newer FPU PPU core."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,observer,elf=map(lambda x:Path(x).resolve(),sys.argv[1:4])
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
for command,expected in (
    ("--lv2-cell-page-gcm-flip-waiting",["prx.unhandled=cellGcmSys:0x21397818","retired=18512"]),
    ("--lv2-cell-page-gcm-flip-append",["stop=model-limit pc=0x13dc0 opcode=0x901c0000 retired=18574","prx.calls=43",
        "gcm.flip_append commands=1 last_ea=0x3010154c last_id=0 completed=0 irq=0 frame=0",
        "gcm.fifo_pointers guest_put=0x1554 consumer_get=0x1000"])):
    p=subprocess.run([str(app),command,str(elf),"500000"],capture_output=True,text=True)
    print(p.stdout,end="",flush=True)
    assert p.returncode==1 and not p.stderr
    for needle in expected+["publishes=0","renderer=0 frame=0"]:
        assert needle in p.stdout,needle
subprocess.run([str(observer),str(elf)],check=True)
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
