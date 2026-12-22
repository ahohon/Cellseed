#!/usr/bin/env python3
"""Read-only pinned public CLI trace using diagnostic newer FPU core."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
for command,expected in (
    ("--lv2-cell-page-gcm-display-setup",["prx.unhandled=cellSysutil:0x9d98afa0","retired=15423","prx.calls=38"]),
    ("--lv2-cell-page-gcm-sysutil-registry",["prx.unhandled=cellSysutil:0x189a74da","retired=15971","prx.calls=39",
        "sysutil.registry registrations=1 unregistrations=0 callback_dispatch=0 event_source=0",
        "sysutil.callback slot=0 descriptor=0x300b8 userdata=0x0"])):
    p=subprocess.run([str(app),command,str(elf),"500000"],capture_output=True,text=True)
    print(p.stdout,end="",flush=True)
    assert p.returncode==1 and not p.stderr
    for needle in expected+["publishes=0","renderer=0 frame=0"]:
        assert needle in p.stdout,needle
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
