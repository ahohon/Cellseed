"""Actual unchanged public static1 first attempted shader-bearing FIFO publication."""
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import sys
PINNED="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"
def sha(b):return hashlib.sha256(b).hexdigest()
def run(exe,elf):
    p=subprocess.run([exe,elf,"--large-arena","--debug-output","--tiled-pitch","--tile-info","--bind-tile","--depth-tile-metadata","--flip-handler"],capture_output=True,timeout=60)
    assert p.returncode==0 and not p.stderr and len(p.stdout)<1_000_000,(p.returncode,p.stderr)
    return p.stdout.decode("ascii").replace("\r\n","\n")
def check_capture(raw,blob):
    pairs=[tuple(int(x,16) for x in m) for m in re.findall(r"^FIFO_WORD io=0x([0-9a-f]+) word=0x([0-9a-f]+)$",raw,re.M)]
    assert [a for a,_ in pairs]==list(range(0x1000,0x127c,4))
    words=[v for _,v in pairs]
    fifo=struct.pack(">"+str(len(words))+"I",*words)
    assert len(fifo)==636 and sha(fifo)=="3afba6c2fae3017a43d97b1c8daa6bbf7424ef7134b95b72b67fe38b74139858"
    packets=[]
    i=0
    while i<len(words):
        h=words[i];count=(h>>18)&0x7ff
        assert h&~0x5ffc1ffc==0 and count and i+count<len(words)
        packets.append((0x1000+i*4,h&0x1ffc,h&0x40000000,words[i+1:i+1+count]))
        i+=count+1
    assert i==len(words)
    def single(method):
        p=[p for p in packets if p[1]==method]
        assert len(p)==1,(hex(method),p)
        return p[0]
    vp=struct.pack(">24I",*single(0xb80)[3])
    fpo=blob[0x20524:0x20654];vpo=blob[0x20654:0x209b4]
    assert struct.unpack_from(">8I",fpo)==(0x1b5c,6,0x130,3,0x20,0xe0,0x30,0x100)
    assert struct.unpack_from(">8I",vpo)==(0x1b5b,6,0x360,11,0x20,0x2e0,0x60,0x300)
    assert vp==vpo[0x300:0x360] and sha(vp)=="263b2000a7513eba69da0133dd1406d985703d580e4963eba7675242020323c4"
    assert single(0x1e9c)[3]==[0,0]
    assert single(0x1efc)[3]==[0x100,0x3f800000,0,0,0,0,0x3f800000,0x80000000,0,0,0,0xbf80068e,0xc0000347,0,0,0xbf800000,0]
    assert single(0x8e4)[3]==[0xb43001]
    assert single(0x1740)[3]==[0x1832] and single(0x1744)[3]==[0x1844] and single(0x1748)[3]==[0x1822]
    assert single(0x1680)[3]==[0xb40000] and single(0x1684)[3]==[0xb4000c] and single(0x1688)[3]==[0xb40010]
    assert [p[3] for p in packets if p[1]==0x1808]==[[5],[0]] and single(0x1814)[3]==[0x05000000]
    assert single(0x50)[3]==[1]
    fp=bytes.fromhex(re.search(r"^LOCAL_CAPTURE FP offset=0xb43000 bytes=48 hex=([0-9a-f]+) \(read-only\)$",raw,re.M)[1])
    assert fp==fpo[0x100:0x130] and sha(fp)=="56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472"
    vertices=bytes.fromhex(re.search(r"^LOCAL_CAPTURE VERTICES offset=0xb40000 bytes=144 hex=([0-9a-f]+) \(read-only\)$",raw,re.M)[1])
    assert len(vertices)==144 and sha(vertices)=="a3f1a2b969e6a3d8d636b38c50f62a5ee9735380ba463022b655caefe78cd11f"
    expected=[(-1,-1,-1,0xffffffff,0,0),(1,-1,-1,0xffffffff,1,0),(-1,1,-1,0xffffffff,0,1),
              (1,-1,-1,0xffffffff,1,0),(-1,1,-1,0xffffffff,0,1),(1,1,-1,0xffffffff,1,1)]
    assert vertices==b"".join(struct.pack(">fffIff",*v) for v in expected)
    print(f"Captured FIFO bytes={len(fifo)} words={len(words)} packets={len(packets)} SHA256={sha(fifo)}")
    print(f"Actual VP96B exact original source SHA256={sha(vp)}")
    print(f"Actual FP48B exact original source SHA256={sha(fp)}")
    print(f"Actual vertices144B, six records exact SHA256={sha(vertices)}")
def main():
    trace,elf=map(lambda x:Path(x).resolve(),sys.argv[1:3])
    blob=elf.read_bytes();assert sha(blob)==PINNED
    nid=lambda name:int.from_bytes(hashlib.sha1(name.encode()+bytes.fromhex("6759659904250490566427499489741a")).digest()[:4],"little")
    assert nid("cellGcmSetFlipHandler")==0xa41ef7e8
    raw=run(trace,elf);assert run(trace,elf)==raw
    for needle in (
       "NATURAL import cellGcmSys:0xa41ef7e8 pc=0x1ff00e8 r3=0x300e0 r4=0x300e8 r5=0x0 r6=0xa0021c9c after=50866\n"
       "NATURAL result r3=0x300e0 stop=budget after=50867",
       "NATURAL stop=model-limit pc=0x136f4 opcode=0x901c0000 retired=54125 imports=133 tty=277",
       "GCM_FLIP_HANDLER registrations=1 unregistrations=0 initial_toc=0x380f8 (no invocation)",
       "GCM_FLIP_HANDLER descriptor=0x300e0 entry=0x10984 toc=0x380f8 toc_anchor=0x300f8",
       "GCM_TILE requests=2 (descriptor metadata only)",
       "GCM_BIND_TILE requests=2 (bound-bit metadata only)",
       "GCM_DEPTH_TILE_METADATA comp9 tag only; raster profile excluded",
       "GCM io=0x30100000 context=0x60000000 begin=0x30101000 current=0x3010127c end=0x30107ffc PUT=0x127c GET=0x1000 accepted_publications=0",
       "FIFO_CAPTURE io_begin=0x1000 io_end=0x127c bytes=636 published_prefix=636 (read-only)",
       "No renderer invoked; no frame claim.",
    ):assert needle in raw,needle
    tty=bytes.fromhex(next(line[8:] for line in raw.splitlines() if line.startswith("TTY_HEX ")))
    assert len(tty)==554 and sha(tty)=="38ef71b27a6a26b951ce58bc062415dc39886c6a56e6c308eefcbbca3aa84549"
    print(raw,end="");check_capture(raw,blob)
    # Owned negative copies of observer log only, never modify guest input.
    for bad in (
       raw.replace("FIFO_WORD io=0x118c word=0x401f9c6c","FIFO_WORD io=0x118c word=0x401f9c6d",1),
       raw.replace("FIFO_WORD io=0x1278 word=0x1\n","",1),
       raw.replace("LOCAL_CAPTURE FP offset=0xb43000","LOCAL_CAPTURE FP offset=0xb43010",1),
       raw.replace("hex=8c000140","hex=8c000141",1),
       raw.replace("hex=bf800000","hex=3f800000",1),
    ):
        assert bad!=raw
        try:check_capture(bad,blob)
        except (AssertionError,TypeError):pass
        else:raise AssertionError("corrupted capture accepted")
    print("Five mutated observer captures rejected; source ELF unmodified.")
    assert sha(elf.read_bytes())==PINNED
    print("Pinned static1 unchanged; two deterministic traces, actual complete VP/FP and six vertices from rejected attempted FIFO publication. No callback invoked, no renderer, no frame.")
if __name__=="__main__":main()
