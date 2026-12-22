#!/usr/bin/env python3
"""Read-only pinned public CLI fixture, on merged 0.25 PPU core."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
for command,expected in (
    ("--lv2-cell-page-gcm-virtual-video", ["prx.unhandled=cellGcmSys:0x4ae8d215","retired=4103"]),
    ("--lv2-cell-page-gcm-display-setup",[
        "stop=unsupported-instruction pc=0x11d4c opcode=0xfc006e9c retired=5092",
        "prx.calls=34","display.setup requested_flip_mode=2 mode_requests=1 buffer_updates=2 flip_completed=0 irq=0 frame=0",
        "display.buffer id=0 offset=0x0 pitch=5120 width=1280 height=720",
        "display.buffer id=1 offset=0x384000 pitch=5120 width=1280 height=720"])):
    p=subprocess.run([str(app),command,str(elf),"12000"],capture_output=True,text=True)
    print(p.stdout,end="",flush=True)
    assert p.returncode==1 and not p.stderr
    for needle in expected+["publishes=0","renderer=0 frame=0"]:
        assert needle in p.stdout,needle
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
