"""Actual unchanged public static1 first unbound tile descriptor."""
import hashlib
from pathlib import Path
import subprocess
import sys
PINNED="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"
def run(exe,elf):
    p=subprocess.run([exe,elf,"--large-arena","--debug-output","--tiled-pitch","--tile-info"],capture_output=True,timeout=60)
    assert p.returncode==0 and not p.stderr and len(p.stdout)<1_000_000,(p.returncode,p.stderr)
    return p.stdout.decode("ascii").replace("\r\n","\n")
def main():
    trace,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    suffix=bytes.fromhex("6759659904250490566427499489741a")
    nid=lambda name:int.from_bytes(hashlib.sha1(name.encode()+suffix).digest()[:4],"little")
    assert nid("cellGcmSetTileInfo")==0xbd100dbc
    assert nid("cellGcmBindTile")==0x4524cccd
    raw=run(trace,elf);assert run(trace,elf)==raw
    for needle in (
       "NATURAL import cellGcmSys:0xbd100dbc pc=0x1ff0138 r3=0x0 r4=0x0 r5=0x0 r6=0x780000 after=30399\n"
       "GCM_TILE_ARGS r3=0x0 r4=0x0 r5=0x0 r6=0x780000 r7=0x1400 r8=0x0 r9=0x0 r10=0x0\n"
       "NATURAL result r3=0x0 stop=budget after=30400",
       "NATURAL import cellGcmSys:0x4524cccd pc=0x1ff0058 r3=0x0 r4=0x0 r5=0x0 r6=0x780000 after=30417",
       "NATURAL stop=unhandled-import pc=0x1ff0058 opcode=0x44000002 retired=30418 imports=83 tty=164",
       "BLOCKED_IMPORT cellGcmSys:0x4524cccd",
       "GCM_TILE requests=1 (unbound metadata only)",
       "GCM_TILE index=0 location=0 offset=0x0 size=0x780000 pitch=0x1400 comp=0 base=0 bank=0 unbound",
       "GCM io=0x30100000 context=0x60000000 begin=0x30101000 current=0x30101000 end=0x30107ffc PUT=0x1000 GET=0x1000 accepted_publications=0",
       "FIFO bytes=0",
       "No renderer invoked; no frame claim.",
    ):assert needle in raw,needle
    assert raw.count("GCM_TILE index=")==1 and "FIFO_WORD" not in raw and "FIFO_CAPTURE" not in raw
    tty=bytes.fromhex(next(line[8:] for line in raw.splitlines() if line.startswith("TTY_HEX ")))
    assert len(tty)==328 and hashlib.sha256(tty).hexdigest()=="9ddf086290134b1ff252a549e2c94906d01e5bf5306b261ebf116c045c2e2ae9"
    print(raw,end="")
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    print("Pinned static1 unchanged; two deterministic traces, actual unbound tile descriptor, next BindTile explicit stop. No FIFO bytes.")
if __name__=="__main__":main()
