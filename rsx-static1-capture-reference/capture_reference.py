"""Read-only public static1 actual guest capture, independent offscreen reference."""
import argparse
from fractions import Fraction
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/"fp-mov-reference"))
from fp import HalfConstantProgram
from fixtures import words
from replay import build

ELF_SHA="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"
FIFO_SHA="3afba6c2fae3017a43d97b1c8daa6bbf7424ef7134b95b72b67fe38b74139858"
VP_SHA="263b2000a7513eba69da0133dd1406d985703d580e4963eba7675242020323c4"
FP_SHA="56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472"
VERT_SHA="a3f1a2b969e6a3d8d636b38c50f62a5ee9735380ba463022b655caefe78cd11f"
PNG_SHA="7b6d05e9f08bd5de3c4a99cbec07d9e9279a50dc1ed873cf25b2ebe16de5e69b"
W,H=1280,720
# Pinned primary RPCS3 gcm_enums.h, actual packet start methods, byte units.
# Count>1 follows consecutive registers except data-port methods and the
# non-incrementing INVALIDATE_VERTEX_FILE. Never treat a packet as arbitrary
# independent scalar methods if it represents indexed shader/constant data.
PACKETS=(
(0x194,1,"CONTEXT_DMA_COLOR_A"),(0x18c,1,"CONTEXT_DMA_COLOR_B"),
(0x1b4,2,"CONTEXT_DMA_COLOR_C/D"),(0x198,1,"CONTEXT_DMA_ZETA"),
(0x208,6,"SURFACE_FORMAT/PITCH_A/COLOR_AOFFSET/ZETA_OFFSET/COLOR_BOFFSET/PITCH_B"),
(0x22c,1,"SURFACE_PITCH_Z"),(0x280,4,"SURFACE_PITCH_C/D/COLOR_C/D_OFFSET"),
(0x220,1,"SURFACE_COLOR_TARGET"),(0x2b8,1,"WINDOW_OFFSET"),(0x200,2,"SURFACE_CLIP_H/V"),
(0x1d88,1,"SHADER_WINDOW"),(0x324,1,"COLOR_MASK"),(0x370,1,"COLOR_MASK_MRT"),
(0xa00,2,"VIEWPORT_H/V"),(0x394,2,"CLIP_MIN/MAX"),
(0xa20,8,"VIEWPORT_OFFSET/SCALE"),(0xa20,8,"VIEWPORT_OFFSET/SCALE"),
(0x8c0,2,"SCISSOR_H/V"),(0x1d90,1,"COLOR_CLEAR_VALUE"),(0x310,1,"BLEND_ENABLE"),
(0xa74,1,"DEPTH_TEST_ENABLE"),(0xa6c,1,"DEPTH_FUNC"),
(0x1d8c,1,"ZSTENCIL_CLEAR_VALUE"),(0x1d94,1,"CLEAR_SURFACE"),(0x100,1,"NO_OPERATION"),
(0x1efc,17,"TRANSFORM_CONSTANT_LOAD/DATA"),(0x1e9c,2,"TRANSFORM_PROGRAM_LOAD/START"),
(0xb80,24,"TRANSFORM_PROGRAM_DATA"),(0x1ff0,1,"VERTEX_ATTRIB_INPUT_MASK"),
(0x1ef8,1,"TRANSFORM_TIMEOUT"),(0x8e4,1,"SHADER_PROGRAM"),
(0x1ff4,1,"VERTEX_ATTRIB_OUTPUT_MASK"),(0xb40,1,"TEX_COORD_CONTROL0"),
(0x1d60,1,"SHADER_CONTROL"),(0x1740,1,"VERTEX_DATA_ARRAY_FORMAT0"),
(0x1680,1,"VERTEX_DATA_ARRAY_OFFSET0"),(0x1744,1,"VERTEX_DATA_ARRAY_FORMAT1"),
(0x1684,1,"VERTEX_DATA_ARRAY_OFFSET1"),(0x1748,1,"VERTEX_DATA_ARRAY_FORMAT2"),
(0x1688,1,"VERTEX_DATA_ARRAY_OFFSET2"),(0x1714,3,"INVALIDATE_VERTEX_FILE (non-incrementing)"),
(0x1808,1,"BEGIN_END"),(0x1814,1,"DRAW_ARRAYS"),(0x1808,1,"BEGIN_END"),(0x50,1,"REFERENCE"))
def sha(b):return hashlib.sha256(b).hexdigest()
def exact_hash(b,h):assert sha(b)==h,(sha(b),h)
def capture(log,elf,verbose=True):
    exact_hash(elf,ELF_SHA)
    assert "accepted_publications=0" in log and "PUT=0x127c GET=0x1000" in log
    assert "GCM_FLIP_HANDLER registrations=1 unregistrations=0 initial_toc=0x380f8 (no invocation)" in log
    assert "GCM_DEPTH_TILE_METADATA comp9 tag only; raster profile excluded" in log
    assert "GCM_TILE index=0 location=0 offset=0x0 size=0x780000 pitch=0x1400 comp=0 base=0 bank=0 bound" in log
    assert "GCM_TILE index=1 location=0 offset=0x780000 size=0x3c0000 pitch=0x1400 comp=9 base=0 bank=3 bound" in log
    pairs=[tuple(int(x,16) for x in m) for m in re.findall(r"^FIFO_WORD io=0x([0-9a-f]+) word=0x([0-9a-f]+)$",log,re.M)]
    assert [a for a,_ in pairs]==list(range(0x1000,0x127c,4))
    data=[v for _,v in pairs];fifo=words(*data);exact_hash(fifo,FIFO_SHA)
    i=0;packets=[]
    while i<len(data):
        h=data[i];n=(h>>18)&0x7ff;m=h&0x1ffc;noninc=bool(h&0x40000000)
        assert not h&~0x5ffc1ffc and n and i+n<len(data)
        vals=tuple(data[i+1:i+1+n]);packets.append((0x1000+i*4,m,noninc,vals));i+=1+n
    assert i==len(data) and len(packets)==len(PACKETS)
    state={}
    for (at,m,noninc,vals),(expected,count,name) in zip(packets,PACKETS):
        assert (m,len(vals),noninc)==(expected,count,m==0x1714)
        if verbose:print(f"{at:04x} {name:64s} "+' '.join(f"{v:08x}" for v in vals))
        if m not in (0x1efc,0xb80,0x1808,0x1814,0x1714):
            for j,value in enumerate(vals):state[m+4*j]=value
    def packets_at(method):return [p for p in packets if p[1]==method]
    assert len(packets_at(0xa20))==2 and packets_at(0xa20)[0][3]==packets_at(0xa20)[1][3]
    assert all(state[m]==0xfeed0000 for m in (0x194,0x18c,0x1b4,0x1b8,0x198))
    assert state[0x208]==0x090a0148 and state[0x20c]==state[0x22c]==W*4
    assert state[0x210]==0x3c0000 and state[0x214]==0x780000
    assert state[0x218]==state[0x288]==state[0x28c]==0 and all(state[m]==64 for m in (0x21c,0x280,0x284))
    assert state[0x220]==1 and state[0x2b8]==0 and state[0x1d88]==0x12d0
    assert all(state[m]==W<<16 for m in (0x200,0xa00,0x8c0))
    assert all(state[m]==H<<16 for m in (0x204,0xa04,0x8c4))
    assert tuple(state[m] for m in range(0xa20,0xa40,4))==(0x44200000,0x43b40000,0x3f000000,0,0x44200000,0xc3b40000,0x3f000000,0)
    assert state[0x394]==0 and state[0x398]==0x3f800000 and state[0x324]==0x01010101
    assert state[0x370]==0 and state[0x310]==0 and state[0xa74]==1 and state[0xa6c]==0x201
    assert state[0x1d90]==0x20202020 and state[0x1d8c]==0xffffff00 and state[0x1d94]==0xf1
    assert state[0x1e9c]==state[0x1ea0]==0 and state[0x1ff0]==7 and state[0x1ff4]==0x4020
    assert state[0x1ef8]==0x20ffff and state[0x8e4]==0xb43001 and state[0xb40]==1 and state[0x1d60]==0x02000440
    assert tuple(state[m] for m in (0x1740,0x1744,0x1748))==(0x1832,0x1844,0x1822)
    assert tuple(state[m] for m in (0x1680,0x1684,0x1688))==(0xb40000,0xb4000c,0xb40010)
    assert [p[3] for p in packets_at(0x1808)]==[(5,),(0,)] and packets_at(0x1814)[0][3]==(0x05000000,)
    assert state[0x50]==1 and packets_at(0x1714)[0][3]==(0,0,0)
    matrix=words((17<<18)|0x1efc,*packets_at(0x1efc)[0][3]);vp=words(*packets_at(0xb80)[0][3])
    # Original raw shader bytes, not a byte-swapped approximation.
    exact_hash(vp,VP_SHA);assert vp==elf[0x20954:0x209b4]
    def local(name,offset,n):
        b=bytes.fromhex(re.search(fr"^LOCAL_CAPTURE {name} offset=0x{offset:x} bytes={n} hex=([0-9a-f]+) \(read-only\)$",log,re.M)[1]);assert len(b)==n;return b
    fp=local("FP",0xb43000,48);exact_hash(fp,FP_SHA);assert fp==elf[0x20624:0x20654]
    verts=local("VERTICES",0xb40000,144);exact_hash(verts,VERT_SHA)
    # Surface ranges are logical roles inside bound tile slots, NOT linear physical byte addressing.
    span=W*H*4
    assert state[0x210]+span<=0x780000 and state[0x214]+span<=0xb40000
    if verbose:
        print("45 packets / 159 words / 636 bytes; all named and payload-validated")
        print("Logical color A 1280x720 offset=0x3c0000 in bound tile0; depth Z24S8 at0x780000 in bound comp9 tile1")
        print("First packet refused by capture-only profile = DMA_COLOR_A, 0x194 at IO0x1000.")
        print("First missing independent scalar state of old raster whitelist = BLEND_ENABLE=0 method0x310 at IO0x1104; later TEX_COORD_CONTROL0=1 method0xb40 at IO0x120c.")
    return vp,fp,matrix,verts
def call(argv):
    p=subprocess.run([str(x) for x in argv],capture_output=True,timeout=60)
    if p.returncode:raise RuntimeError(p.stderr.decode())
    return p.stdout
def exact_position_cpu(worker,root,vp,matrix,verts):
    v,c,i=(root/"vp.bin",root/"matrix.bin",root/"vertices.bin")
    for p,b in zip((v,c,i),(vp,matrix,verts)):p.write_bytes(b)
    got=[tuple(int(w,16) for w in row.split()) for row in call([worker,"cpu",v,c,i]).decode().splitlines()]
    coeff=struct.unpack(">16f",matrix[8:]);rows=[tuple(Fraction(x) for x in coeff[m:m+4]) for m in range(0,16,4)]
    expected=[]
    for p in range(0,len(verts),24):
        x,y,z,rgba,u,t=struct.unpack_from(">fffIff",verts,p);pos=(x,y,z,1)
        assert rgba==0xffffffff
        # Independently exact rational matrix multiplication. No host float rounding assumed.
        out=[sum(Fraction(a)*b for a,b in zip(pos,row)) for row in rows]
        assert out==[Fraction(x),Fraction(y),-1,1]
        desired=struct.unpack(">12I",struct.pack(">12f",*[float(x) for x in out],1,1,1,1,u,t,0,1));expected.append(desired)
    assert got==expected
    print("Actual six vertices: 72/72 CPU VP POSITION/COL0/TEX0 words exact independent rational matrix (z=-w, w=1)")
    shader=call([worker,"vertex",v,c,i]).decode()
    for path,bad in ((v,vp[:-1]),(c,matrix[:-4]),(i,verts[:-4]),(i,verts[:12]+b"\x00"+verts[13:])):
        prev=path.read_bytes();path.write_bytes(bad)
        p=subprocess.run([str(x) for x in (worker,"cpu",v,c,i)],capture_output=True,timeout=10)
        assert p.returncode and not p.stdout
        path.write_bytes(prev)
    print("Four malformed worker inputs atomically rejected")
    return shader

def quantize(v):
    assert 0<=v<=1
    s=v*255
    assert s-int(s)!=Fraction(1,2),"UNORM tie outside exact profile"
    return int(s+Fraction(1,2))
def center(x,y,width,height):
    return Fraction(2*x+1,2*width),Fraction(2*(height-1-y)+1,2*height)
def exact_half(v):
    try:return Fraction(struct.unpack(">e",struct.pack(">e",float(v)))[0])==v
    except OverflowError:return False
def eligible(width,height):
    xs=[x for x in range(width) if exact_half(center(x,0,width,height)[0])]
    ys=[y for y in range(height) if exact_half(center(0,y,width,height)[1])]
    return ((x,y) for y in ys for x in xs)
def reference_pixels(program,width,height):
    # Only independently admitted exact binary16 coordinates are interpreted
    # by the current bounded FP decoder. Other pixels remain unknown here.
    expected={}
    for x,y in eligible(width,height):
        u,v=center(x,y,width,height)
        got=program.evaluate((float(u),float(v),0,1))
        want=(0,quantize(v),quantize(u),255)
        assert tuple(quantize(Fraction(x)) for x in got)==want
        expected[(x,y)]=bytes(want)
    return expected
def public_compare(program,png):
    from PIL import Image
    exact_hash(png.read_bytes(),PNG_SHA)
    im=Image.open(png).convert("RGBA");assert im.size==(720,480)
    exact=reference_pixels(program,*im.size)
    matches=sum(bytes(im.getpixel(p))==v for p,v in exact.items())
    mismatch=[(p,tuple(v),im.getpixel(p)) for p,v in exact.items() if bytes(im.getpixel(p))!=v]
    maxdelta=max((abs(a-b) for _,v,w in mismatch for a,b in zip(v,w)),default=0)
    print(f"Published 720x480 direct normalized center model: exact-half inputs={len(exact)} exact RGBA8={matches} mismatches={len(mismatch)} max_channel_delta={maxdelta}")
    assert (len(exact),matches,len(mismatch),maxdelta)==(512,480,32,1)
    # This is NOT a proven capture/resampling relation between the two extents.
    # Preserve the physical PNG mismatch without fitting sampling/rounding.
def vulkan_compare(root,worker,cc,val,vertex_source,program,expected):
    vert=build(vertex_source,"vert",root,cc,val)
    frag=build(program.glsl(),"frag",root,cc,val);fpout=root/"original.frag.spv";frag.rename(fpout)
    out=root/"host.rgba"
    print(call([worker,root/"matrix.bin",root/"vertices.bin",vert,fpout,out]).decode().strip())
    raw=out.read_bytes();assert len(raw)==W*H*4
    exact_matches=sum(raw[(y*W+x)*4:(y*W+x)*4+4]==v for (x,y),v in expected.items())
    print(f"Actual logical {W}x{H} original VP/FP host RGBA8 SHA256={sha(raw)}")
    print(f"Exact-half eligible CPU/Vulkan RGBA8 matches={exact_matches}/{len(expected)}; remaining={W*H-len(expected)} not admitted by exact FP model")
    assert exact_matches==len(expected)
    depth=Path(str(out)+".depth").read_bytes()
    assert len(depth)==W*H*3 and depth==bytes(len(depth))
    print(f"Logical Vulkan D24 depth sample values: {W*H}/{W*H}=0 exact, canonical BE24 SHA256={sha(depth)} (chosen depth-write reference; no physical tile bytes)")
    # Instrumented passes expose raw interpolant bits and binary16 packing
    # as four RGBA8 bytes. Compare on the host (independent math), not an
    # in-shader arithmetic/equality probe. This is diagnostic, not FP output.
    probe_src="""#version 450
layout(location=0) in vec4 tex0;
layout(location=0) out vec4 target;
void main(){
    uint w=WORD;
    target=vec4(w&255u,(w>>8)&255u,(w>>16)&255u,(w>>24)&255u)/255.0;
}
"""
    captures={}
    for tag,expr in (("x","floatBitsToUint(tex0.x)"),("y","floatBitsToUint(tex0.y)"),("half","packHalf2x16(tex0.xy)")):
        mod=build(probe_src.replace("WORD",expr),"frag",root,cc,val)
        outx=root/(tag+".rgba")
        call([worker,root/"matrix.bin",root/"vertices.bin",vert,mod,outx])
        captures[tag]=outx.read_bytes();assert len(captures[tag])==len(raw)
    exact_interp=half_matches=exact_x=exact_y=0
    worst=0
    for x,y in expected:
        at=(y*W+x)*4;u,v=center(x,y,W,H)
        gx,gy=(captures[k][at:at+4] for k in ("x","y"))
        dx=struct.pack("<f",float(u));dy=struct.pack("<f",float(v))
        exact_x+=gx==dx;exact_y+=gy==dy;exact_interp+=(gx==dx and gy==dy)
        worst=max(worst,abs(int.from_bytes(gx,"little")-int.from_bytes(dx,"little")),
                  abs(int.from_bytes(gy,"little")-int.from_bytes(dy,"little")))
        half_matches+=captures["half"][at:at+4]==struct.pack("<ee",float(u),float(v))
    print(f"Raw Vulkan interpolation words: joint exact={exact_interp}/{len(expected)}, U exact={exact_x}, V exact={exact_y}, max IEEE word delta={worst}")
    assert half_matches==len(expected)
    print(f"Independent host binary16 packing probe {half_matches}/{len(expected)} exact ideal UV values; this is not a measured PS3 interpolation/rounding rule")
    return raw
def main():
    a=argparse.ArgumentParser(description=__doc__)
    a.add_argument("--capture",type=Path,required=True);a.add_argument("--elf",type=Path,required=True);a.add_argument("--png",type=Path,required=True)
    a.add_argument("--worker",type=Path,required=True);a.add_argument("--vulkan",nargs=3,metavar=("WORKER","GLSLANG","SPIRV_VAL"));a.add_argument("--output",type=Path)
    p=a.parse_args();log=p.capture.read_text();elf=p.elf.read_bytes()
    vp,fp,matrix,verts=capture(log,elf)
    for bad in (log.replace("FIFO_WORD io=0x118c word=0x401f9c6c","FIFO_WORD io=0x118c word=0x401f9c6d",1),
                log.replace("FIFO_WORD io=0x1278 word=0x1\n","",1),log.replace("hex=8c000140","hex=8c000141",1),
                log.replace("hex=bf800000","hex=3f800000",1),log.replace("accepted_publications=0","accepted_publications=1",1)):
        assert bad!=log
        try:capture(bad,elf,False)
        except (AssertionError,TypeError):pass
        else:raise AssertionError("corrupted capture admitted")
    from fp import decode_half_constant
    program=decode_half_constant(fp);assert isinstance(program,HalfConstantProgram)
    print("Five corrupt capture copies rejected; unchanged original external ELF")
    # FP packet location/control were validated from actual FIFO and exact
    # raw local window; use the raw instruction decoder, not a rebased bind.
    expected=reference_pixels(program,W,H);assert len(expected)==4096
    print(f"Actual geometry logical 1280x720 exact-half domain: {len(expected)} eligible samples; CPU VP/FP rational result verified, rest refused by exact FP domain")
    public_compare(program,p.png)
    with tempfile.TemporaryDirectory() as d:
        root=Path(d);source=exact_position_cpu(p.worker.resolve(),root,vp,matrix,verts)
        if p.vulkan:
            worker,cc,val=p.vulkan
            raw=vulkan_compare(root,Path(worker).resolve(),cc,val,source,program,expected)
            if p.output:p.output.write_bytes(raw)
        else:assert p.output is None
    exact_hash(p.elf.read_bytes(),ELF_SHA)
    print("Logical offscreen reference only; original guest GET unadvanced in capture, compressed/tiled physical storage and callback/flip delivery not modeled.")
if __name__=="__main__":main()
