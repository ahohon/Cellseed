"""Pinned static1 natural 18MiB allocation/GCM initialization (capture-only)."""
import hashlib
from pathlib import Path
import subprocess
import sys
PINNED="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"

def run(exe,elf):
    p=subprocess.run([exe,elf,"--large-arena"],capture_output=True,timeout=45)
    assert p.returncode==0 and not p.stderr and len(p.stdout)<1_000_000,(p.returncode,p.stderr)
    return p.stdout.decode("ascii").replace("\r\n","\n")
def main():
    trace,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    raw=run(trace,elf);assert run(trace,elf)==raw
    for needle in (
       "arena_bytes=33554432",
       "NATURAL syscall 15c pc=0x1a97c r3=0x1200000 r4=0x400 r5=0xd0100c10 r6=0x0 after=2829\n"
       "NATURAL result r3=0x0 stop=budget after=2830\n"
       "NATURAL allocated EA=0x30000000 after=2830",
       "NATURAL import cellGcmSys:0x15bae46b pc=0x1ff0018 r3=0x30e00 r4=0x10000 r5=0x1000000 r6=0x30100000 after=3919\n"
       "NATURAL result r3=0x0 stop=budget after=3920",
       "NATURAL import cellGcmSys:0x51c9d62b pc=0x1ff0078 r3=0x2",
       "NATURAL stop=unhandled-import pc=0x1ff0078 opcode=0x44000002 retired=3944 imports=24 tty=0",
       "USER_ARENA total=33554432 available=14680064",
       "GCM io=0x30100000 context=0x60000000 begin=0x30101000 current=0x30101000 end=0x30107ffc PUT=0x1000 GET=0x1000 accepted_publications=0",
       "FIFO bytes=0",
       "No renderer invoked; no frame claim.",
    ):assert needle in raw,needle
    assert "FIFO_WORD" not in raw and "FIFO_CAPTURE" not in raw
    print(raw,end="")
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    print("Pinned static1 unchanged, two deterministic traces: actual 18MiB allocation and GCM init succeed; debug-level import is next stop, FIFO still empty.")
if __name__=="__main__":main()
