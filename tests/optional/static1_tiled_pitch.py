"""Actual unchanged public static1 tiled pitch continuation, with explicit STWX dependency."""
import hashlib
from pathlib import Path
import subprocess
import sys
PINNED="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"
def run(exe,elf):
    p=subprocess.run([exe,elf,"--large-arena","--debug-output","--tiled-pitch"],capture_output=True,timeout=60)
    assert p.returncode==0 and not p.stderr and len(p.stdout)<1_000_000,(p.returncode,p.stderr)
    return p.stdout.decode("ascii").replace("\r\n","\n")
def main():
    trace,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    suffix=bytes.fromhex("6759659904250490566427499489741a")
    nid=lambda name:int.from_bytes(hashlib.sha1(name.encode()+suffix).digest()[:4],"little")
    assert nid("cellGcmGetTiledPitchSize")==0x055bd74d
    assert nid("cellGcmSetTileInfo")==0xbd100dbc
    raw=run(trace,elf);assert run(trace,elf)==raw
    for at,args in ((4068,"r4=0x500 r5=0xd0100d7c r6=0x30100000"),(4179,"r4=0x500 r5=0x0 r6=0x0"),(4200,"r4=0x500 r5=0x0 r6=0x0")):
        assert f"NATURAL import cellGcmSys:0x55bd74d pc=0x1ff0008 r3=0x1400 {args} after={at}\nNATURAL result r3=0x1400 stop=budget after={at+1}" in raw
    assert raw.count("NATURAL import cellGcmSys:0x55bd74d")==3
    assert "NATURAL import cellGcmSys:0x21ac3697 pc=0x1ff0038 r3=0xc0780000 r4=0x30cac" in raw
    baseline="NATURAL stop=unsupported-instruction pc=0x11280 opcode=0x7d69012e retired=30346 imports=81 tty=164"
    with_stwx="NATURAL stop=unhandled-import pc=0x1ff0138 opcode=0x44000002 retired=30400 imports=82 tty=164"
    assert (baseline in raw)!=(with_stwx in raw)
    if with_stwx in raw:
        assert "BLOCKED_IMPORT cellGcmSys:0xbd100dbc" in raw
        assert "NATURAL import cellGcmSys:0xbd100dbc pc=0x1ff0138 r3=0x0 r4=0x0 r5=0x0 r6=0x780000 after=30399" in raw
    tty=bytes.fromhex(next(line[8:] for line in raw.splitlines() if line.startswith("TTY_HEX ")))
    assert len(tty)==328 and hashlib.sha256(tty).hexdigest()=="9ddf086290134b1ff252a549e2c94906d01e5bf5306b261ebf116c045c2e2ae9"
    assert "GCM_DEBUG wire=2 named_level=1 requests=1 (metadata only)" in raw
    assert "GCM io=0x30100000 context=0x60000000 begin=0x30101000 current=0x30101000 end=0x30107ffc PUT=0x1000 GET=0x1000 accepted_publications=0" in raw
    assert "FIFO bytes=0" in raw and "FIFO_WORD" not in raw and "FIFO_CAPTURE" not in raw
    assert "No renderer invoked; no frame claim." in raw
    print(raw,end="")
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==PINNED
    print("Pinned static1 unchanged; two deterministic traces, three exact pitch queries, boundary="+("cellGcmSetTileInfo with STWX" if with_stwx in raw else "STWX absent")+". No FIFO bytes.")
if __name__=="__main__":main()
