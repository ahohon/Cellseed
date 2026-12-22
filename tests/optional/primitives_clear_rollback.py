#!/usr/bin/env python3
"""Verify untouched original stages clear and complete VRAM rollback, no draw."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,observer,elf=map(lambda x:Path(x).resolve(),sys.argv[1:4])
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
for command,expected in (
    ("--lv2-cell-page-gcm-surface-state",["rsx.raster_reject io=0x11f8 header=0x41d94 method=0x1d94 value=0xf1 staged_packets=9 staged_writes=25 committed=0"]),
    ("--lv2-cell-page-gcm-clear-state",["rsx.raster_reject io=0x1208 header=0x41ee0 method=0x1ee0 value=0x40a00000 staged_packets=9 staged_writes=25 committed=0",
        "rsx.clear_state packets=0 writes=0 clears=0 color_pixels=0 depth_pixels=0 draw=0 frame=0",
        "rsx.clear_reject staged_packets=1 staged_operations=1 staged_color_pixels=921600 staged_depth_pixels=921600 committed=0"])):
    p=subprocess.run([str(app),command,str(elf),"500000"],capture_output=True,text=True)
    print(p.stdout,end="",flush=True)
    assert p.returncode==1 and not p.stderr
    for needle in expected+["gcm.fifo_pointers guest_put=0x1554 consumer_get=0x1000",
        "stop=model-limit pc=0x13dc0 opcode=0x901c0000 retired=18574","publishes=0","renderer=0 frame=0"]:
        assert needle in p.stdout,needle
subprocess.run([str(observer),str(elf)],check=True)
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
