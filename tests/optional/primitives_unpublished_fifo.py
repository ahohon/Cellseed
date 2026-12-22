#!/usr/bin/env python3
"""Read-only pinned public CLI and unpublished FIFO observer for newer PPU core."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,observer,elf=map(lambda x:Path(x).resolve(),sys.argv[1:4])
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
for command,expected in (
    ("--lv2-cell-page-gcm-sysutil-registry",["prx.unhandled=cellSysutil:0x189a74da","retired=15971"]),
    ("--lv2-cell-page-gcm-sysutil-poll",["prx.unhandled=cellGcmSys:0xb2e761d4","retired=18470","prx.calls=40",
        "sysutil.pending count=0 empty_polls=1 blocked_polls=0 dispatch=0 event_source=0"])):
    p=subprocess.run([str(app),command,str(elf),"500000"],capture_output=True,text=True)
    print(p.stdout,end="",flush=True)
    assert p.returncode==1 and not p.stderr
    for needle in expected+["publishes=0","renderer=0 frame=0"]:
        assert needle in p.stdout,needle
subprocess.run([str(observer),str(elf)],check=True)
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
