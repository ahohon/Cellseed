#!/usr/bin/env python3
"""Verify untouched original stages shader parameters, no accepted draw."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
for command,expected in (
    ("--lv2-cell-page-gcm-transform-state",["rsx.raster_reject io=0x10e8 header=0x41ff0 method=0x1ff0 value=0x9 staged_packets=9 staged_writes=25 committed=0"]),
    ("--lv2-cell-page-gcm-shader-parameters",["rsx.raster_reject io=0x1140 header=0x41740 method=0x1740 value=0x1032 staged_packets=9 staged_writes=25 committed=0",
        "rsx.shader_parameters packets=0 writes=0 uploaded_constants=0 execution=0 frame=0",
        "rsx.parameter_reject staged_packets=3 staged_writes=19 committed=0"])):
    p=subprocess.run([str(app),command,str(elf),"500000"],capture_output=True,text=True)
    print(p.stdout,end="",flush=True)
    assert p.returncode==1 and not p.stderr
    for needle in expected+["gcm.fifo_pointers guest_put=0x1554 consumer_get=0x1000",
        "stop=model-limit pc=0x13dc0 opcode=0x901c0000 retired=18574","publishes=0","renderer=0 frame=0"]:
        assert needle in p.stdout,needle
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
