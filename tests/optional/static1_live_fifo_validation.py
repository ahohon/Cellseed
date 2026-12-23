"""Pinned unchanged public static1 first attempted live FIFO validation."""
import hashlib
from pathlib import Path
import subprocess
import sys
exe, elf = map(lambda value: Path(value).resolve(), sys.argv[1:3])
sha = lambda b: hashlib.sha256(b).hexdigest()
original = elf.read_bytes()
assert sha(original) == "1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"
state_prefix = len(sys.argv) == 4 and sys.argv[3] == "--state-prefix"
result = subprocess.run([exe,elf]+(["--state-prefix"] if state_prefix else []), capture_output=True, timeout=300)
assert result.returncode == 0 and not result.stderr, (result.returncode,result.stdout,result.stderr)
raw = result.stdout.decode("ascii")
for name, length, digest in [
    ("FIFO_HEX",636,"3afba6c2fae3017a43d97b1c8daa6bbf7424ef7134b95b72b67fe38b74139858"),
    ("VP_HEX",96,"263b2000a7513eba69da0133dd1406d985703d580e4963eba7675242020323c4"),
    ("FP_HEX",48,"56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472"),
    ("VERTEX_HEX",144,"a3f1a2b969e6a3d8d636b38c50f62a5ee9735380ba463022b655caefe78cd11f")
]:
    value = bytes.fromhex(next(line.split()[1] for line in raw.splitlines() if line.startswith(name+" ")))
    assert len(value) == length and sha(value) == digest
    print(name,len(value),sha(value))
if state_prefix:
    # Independent extraction of register writes from the actual SHA-pinned
    # FIFO, without using the runtime's register collection or whitelist.
    import struct
    fifo = bytes.fromhex(next(line.split()[1] for line in raw.splitlines() if line.startswith("FIFO_HEX ")))
    words = struct.unpack(">"+str(len(fifo)//4)+"I",fifo)
    state = {}; i = 0; packets = 0
    while 0x1000+4*i < 0x1124:
        h=words[i];count=(h>>18)&0x7ff;method=h&0x1ffc
        assert count and not (h&0x40000000)
        for k,arg in enumerate(words[i+1:i+1+count]):
            address=method+4*k
            state[address]=(arg,state.get(address,(None,0))[1]+1)
        packets+=1;i+=count+1
    assert 0x1000+4*i == 0x1124 and words[i:i+2] == (0x00041d94,0xf1)
    actual={}
    for line in raw.splitlines():
        if line.startswith("STATE_REG "):
            _,method,value,writes=line.split()
            assert int(method,16) not in actual
            actual[int(method,16)]=(int(value,16),int(writes))
    assert packets==23 and len(state)==42 and sum(writes for value,writes in state.values())==50
    assert actual==state
    assert "STATE_PREFIX actual committed GET=1124 PUT=127c REF=ffffffff packets=23 writes=50 unique=42 first clear refused method=1d94 value=f1" in raw
else:
    assert "STATE_PREFIX" not in raw and "STATE_REG" not in raw
assert raw.count("REFUSED fault=") == 9
assert "BASELINE no validator, same refusal GET1000 PUT127c" in raw
assert original == elf.read_bytes()
print(raw)
print("Actual metadata state-only prefix consumed; first clear refused. Nine observer controls. No renderer or frame." if state_prefix else "Actual capture validated, never consumed. Nine observer controls. No renderer or frame.")
