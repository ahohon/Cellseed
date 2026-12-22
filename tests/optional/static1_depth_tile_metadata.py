"""Actual unchanged public static1 two bound tile descriptors; comp9 tag only."""
import hashlib
from pathlib import Path
import subprocess
import sys
PINNED="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"
def run(exe,elf):
    p=subprocess.run([exe,elf,"--large-arena","--debug-output","--tiled-pitch","--tile-info","--bind-tile","--depth-tile-metadata"],capture_output=True,timeout=60)
    assert p.returncode==0 and not p.stderr and len(p.stdout)<1_000_000,(p.returncode,p.stderr)
    return p.stdout.decode("ascii").replace("\r\n","\n")
def main():
    trace,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    nid=lambda name:int.from_bytes(hashlib.sha1(name.encode()+bytes.fromhex("6759659904250490566427499489741a")).digest()[:4],"little")
    assert nid("cellGcmSetFlipHandler")==0xa41ef7e8
    raw=run(trace,elf);assert run(trace,elf)==raw
    for needle in (
       "NATURAL import cellGcmSys:0xbd100dbc pc=0x1ff0138 r3=0x1 r4=0x0 r5=0x780000 r6=0x3c0000 after=30450\n"
       "GCM_TILE_ARGS r3=0x1 r4=0x0 r5=0x780000 r6=0x3c0000 r7=0x1400 r8=0x9 r9=0x0 r10=0x3\n"
       "NATURAL result r3=0x0 stop=budget after=30451",
       "NATURAL import cellGcmSys:0x4524cccd pc=0x1ff0058 r3=0x1 r4=0x0 r5=0x780000 r6=0x3c0000 after=30468\n"
       "NATURAL result r3=0x0 stop=budget after=30469",
       "NATURAL import cellSysutil:0x9d98afa0 pc=0x1ff01b8 r3=0x0 r4=0x300e8",
       "NATURAL import cellGcmSys:0xa41ef7e8 pc=0x1ff00e8 r3=0x300e0 r4=0x300e8 r5=0x0 r6=0xa0021c9c after=50866",
       "NATURAL stop=unhandled-import pc=0x1ff00e8 opcode=0x44000002 retired=50867 imports=126 tty=277",
       "BLOCKED_IMPORT cellGcmSys:0xa41ef7e8",
       "GCM_TILE requests=2 (descriptor metadata only)",
       "GCM_BIND_TILE requests=2 (bound-bit metadata only)",
       "GCM_TILE index=0 location=0 offset=0x0 size=0x780000 pitch=0x1400 comp=0 base=0 bank=0 bound",
       "GCM_TILE index=1 location=0 offset=0x780000 size=0x3c0000 pitch=0x1400 comp=9 base=0 bank=3 bound",
       "GCM_DEPTH_TILE_METADATA comp9 tag only; raster profile excluded",
       "GCM io=0x30100000 context=0x60000000 begin=0x30101000 current=0x30101000 end=0x30107ffc PUT=0x1000 GET=0x1000 accepted_publications=0",
       "FIFO bytes=0",
       "No renderer invoked; no frame claim.",
    ):assert needle in raw,needle
    assert raw.count("GCM_TILE index=")==2 and "FIFO_WORD" not in raw and "FIFO_CAPTURE" not in raw
    tty=bytes.fromhex(next(line[8:] for line in raw.splitlines() if line.startswith("TTY_HEX ")))
    assert len(tty)==554 and hashlib.sha256(tty).hexdigest()=="38ef71b27a6a26b951ce58bc062415dc39886c6a56e6c308eefcbbca3aa84549"
    print(raw,end="")
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    print("Pinned static1 unchanged; two deterministic traces, actual comp9 tile tag and bound bit only; next flip handler import explicit stop. No FIFO bytes.")
if __name__=="__main__":main()
