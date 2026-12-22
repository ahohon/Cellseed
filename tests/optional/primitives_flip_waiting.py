#!/usr/bin/env python3
"""Verify untouched original and waiting-only reset on newer FPU PPU core."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
for command,expected in (
    ("--lv2-cell-page-gcm-sysutil-poll",["prx.unhandled=cellGcmSys:0xb2e761d4","retired=18470"]),
    ("--lv2-cell-page-gcm-flip-waiting",["prx.unhandled=cellGcmSys:0x21397818","retired=18512","prx.calls=41",
        "gcm.flip_status=waiting resets=1 waiting_queries=0 submitted=0 completed=0 irq=0 frame=0"])):
    p=subprocess.run([str(app),command,str(elf),"500000"],capture_output=True,text=True)
    print(p.stdout,end="",flush=True)
    assert p.returncode==1 and not p.stderr
    for needle in expected+["publishes=0","renderer=0 frame=0"]:
        assert needle in p.stdout,needle
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
