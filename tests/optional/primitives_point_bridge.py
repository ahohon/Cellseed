#!/usr/bin/env python3
"""Verify untouched original with default no-renderer bridge, complete rollback."""
import hashlib
from pathlib import Path
import subprocess
import sys
sha="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
app,observer,elf=map(lambda x:Path(x).resolve(),sys.argv[1:4])
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
print("verified public primitives SHA-256",sha,flush=True)
p=subprocess.run([str(app),"--lv2-cell-page-gcm-point-bridge",str(elf),"500000"],capture_output=True,text=True)
print(p.stdout,end="",flush=True)
assert p.returncode==1 and not p.stderr
for needle in ["gcm.fifo_pointers guest_put=0x1554 consumer_get=0x1000",
               "stop=model-limit pc=0x13dc0 opcode=0x901c0000 retired=18574","publishes=0","renderer=0 frame=0",
               "rsx.raster_reject io=0x1220 header=0x41808 method=0x1808 value=0x1",
               "rsx.point_bridge renderer_calls=0 committed_draws=0 renderer_missing=1 renderer_refused=0 padding_refused=0 frame=0"]:
    assert needle in p.stdout,needle
subprocess.run([str(observer),str(elf)],check=True)
assert hashlib.sha256(elf.read_bytes()).hexdigest()==sha
