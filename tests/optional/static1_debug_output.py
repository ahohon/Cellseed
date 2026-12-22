"""Actual unchanged public static1 debug-level continuation (metadata only)."""
import hashlib
from pathlib import Path
import subprocess
import sys
PINNED="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"

def run(exe,elf):
    p=subprocess.run([exe,elf,"--large-arena","--debug-output"],capture_output=True,timeout=45)
    assert p.returncode==0 and not p.stderr and len(p.stdout)<1_000_000,(p.returncode,p.stderr)
    return p.stdout.decode("ascii").replace("\r\n","\n")
def main():
    trace,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    # Public NID computation from pinned ppu_generate_id function.
    suffix=bytes.fromhex("6759659904250490566427499489741a")
    nid=lambda name:int.from_bytes(hashlib.sha1(name.encode()+suffix).digest()[:4],"little")
    assert nid("cellGcmSetDebugOutputLevel")==0x51c9d62b
    assert nid("cellGcmGetTiledPitchSize")==0x055bd74d
    raw=run(trace,elf);assert run(trace,elf)==raw
    for needle in (
       "NATURAL allocated EA=0x30000000 after=2830",
       "NATURAL import cellGcmSys:0x15bae46b pc=0x1ff0018 r3=0x30e00 r4=0x10000 r5=0x1000000 r6=0x30100000 after=3919\n"
       "NATURAL result r3=0x0 stop=budget after=3920",
       "NATURAL import cellGcmSys:0x51c9d62b pc=0x1ff0078 r3=0x2 r4=0x10000 r5=0x1000000 r6=0x30100000 after=3943\n"
       "NATURAL result r3=0x2 stop=budget after=3944",
       "NATURAL import cellSysutil:0x887572d5",
       "NATURAL import cellSysutil:0xe558748d",
       "NATURAL import cellGcmSys:0x55bd74d pc=0x1ff0008 r3=0x1400",
       "NATURAL stop=unhandled-import pc=0x1ff0008 opcode=0x44000002 retired=4069 imports=27 tty=0",
       "GCM_DEBUG wire=2 named_level=1 requests=1 (metadata only)",
       "GCM io=0x30100000 context=0x60000000 begin=0x30101000 current=0x30101000 end=0x30107ffc PUT=0x1000 GET=0x1000 accepted_publications=0",
       "FIFO bytes=0",
    ):assert needle in raw,needle
    assert "FIFO_WORD" not in raw and "FIFO_CAPTURE" not in raw
    print(raw,end="")
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    print("Pinned static1 unchanged, two deterministic traces: actual void debug wire2 preserved, next tiled-pitch query remains explicit stop; no FIFO bytes.")
if __name__=="__main__":main()
