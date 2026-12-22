"""Pinned public unchanged static1 natural guest trace (no renderer or guest patch)."""
import hashlib
from pathlib import Path
import re
import subprocess
import sys
PINNED="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"

def run(exe,elf):
    p=subprocess.run([exe,elf],capture_output=True,timeout=30)
    assert p.returncode==0 and not p.stderr and len(p.stdout)<1_000_000,(p.returncode,p.stderr)
    return p.stdout.decode("ascii").replace("\r\n","\n")
def main():
    trace,negative,elf=map(lambda x:Path(x).resolve(),sys.argv[1:4])
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    print(run(negative,elf),end="")
    raw=run(trace,elf);assert run(trace,elf)==raw # deterministic unchanged original
    for needle in (
       "stack_bytes=65536 prio=1001",
       "NATURAL syscall 15c pc=0x1a97c r3=0x1200000 r4=0x400 r5=0xd0100c10 r6=0x0 after=2829\n"
       "NATURAL result r3=0xffffffff80010004 stop=budget after=2830",
       "NATURAL stop=unhandled-syscall pc=0x1bc6c opcode=0x44000002 retired=14672 imports=60 tty=227",
       "GCM no first-segment context, FIFO bytes=0",
       "No renderer invoked; no frame claim.",
    ):assert needle in raw,needle
    assert "FIFO_WORD" not in raw and "FIFO_CAPTURE" not in raw
    tty=bytes.fromhex(re.search(r"^TTY_HEX ([0-9a-f]+)$",raw,re.M)[1]);assert len(tty)==454
    ch0=bytes(v for ch,v in zip(tty[::2],tty[1::2]) if ch==0)
    ch1=bytes(v for ch,v in zip(tty[::2],tty[1::2]) if ch==1)
    assert b'Assert memalign() @ condition "host_addr != NULL"' in ch0
    assert b"assertion failed" in ch1
    print(raw,end="")
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    print("Pinned static1 ELF unchanged, two deterministic traces; actual allocation ENOMEM precedes GCM, no FIFO capture asserted.")
if __name__=="__main__":main()
