"""Regenerate author-owned fixtures using separate pinned public rsx-cgc, no SDK binaries shipped."""
import itertools,struct,subprocess,sys,tempfile
from pathlib import Path
from fp import decode,bind,Unsupported,MultiplyProgram,AddProgram
from fixtures import HERE,NAMES,raw,words
def compiled(cc,source,profile,root):
    output=root/"compiler.obj"
    r=subprocess.run([cc,"-quiet","-profile","rsx_"+profile,"-bin","-o",str(output),str(source)],
                     capture_output=True,timeout=10)
    if r.returncode:raise ValueError(r.stderr.decode(errors="replace")[-600:])
    data=output.read_bytes();magic,version,ptype,size,offset,n=struct.unpack_from(">IHHIII",data)
    if (magic,version,ptype,size)!=(0x52535853,1,1 if profile=="vp" else 2,len(data)) or offset<64 or offset%16 or n==0 or offset+n>len(data):
        raise ValueError("unexpected upstream object layout")
    return data[offset:offset+n],data[36:64]
def fpmeta(semantic,sw):
    mask=5 if semantic=="col0" else 0x4000
    two=0xffff if semantic=="col0" or all(c in "xy" for c in sw) else 0xfffe
    return struct.pack(">I3H2B16x",mask,int(semantic=="tex0"),two,0,2,0)
def main():
    cc=sys.argv[1]
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        for name in ("dual","dual_alt"):
            b,m=compiled(cc,HERE/(name+".vcg"),"vp",root)
            assert b==raw(name) and m==struct.pack(">3I2HB11x",3,0x4001,0,3,0,1)
        for name in NAMES+("contrast","tex2_mul"):
            b,m=compiled(cc,HERE/(name+".fcg"),"fp",root)
            assert b==raw(name),name
            if name=="contrast":
                p=bind(words(0x000408e4,1,0x00041d60,0x02000440),b)
                assert isinstance(p,MultiplyProgram) and p.source=="col0"
                assert p.lanes==p.lhs==p.rhs==(0,1,2,3)
                assert p.evaluate((0.125,0.5,0.75,1))==(0.015625,0.25,0.5625,1)
                assert m==fpmeta("col0","xyzw"),name
            elif name=="tex2_mul":
                p=bind(words(0x000408e4,1,0x00040b40,1,0x00041d60,0x02000440),b)
                assert isinstance(p,MultiplyProgram) and p.source=="tex0" and p.defined_mask==3
                assert p.evaluate((0.125,0.5,999,999)) == (0.0625,)*4
                assert m==fpmeta("tex0","xyxy"),name
            else:
                p=decode(b);sw="".join("xyzw"[i] for i in p.lanes);assert m==fpmeta(p.source,sw),name
        print("pinned Cg compiled all nine authored fixtures byte-for-byte, metadata checked")
        f=root/"sweep.fcg"
        for sem,label in (("COLOR0","col0"),("TEXCOORD0","tex0")):
            for lanes in itertools.product("xyzw",repeat=4):
                sw="".join(lanes)
                f.write_text("float4 main(float4 c : "+sem+") : COLOR0 { return c."+sw+"; }\n")
                b,meta=compiled(cc,f,"fp",root);p=decode(b)
                if p.source!=label or sw!="".join("xyzw"[i] for i in p.lanes) or meta!=fpmeta(label,sw):
                    raise ValueError(f"mismatch: {sem}.{sw}")
        print("512 genuine single-instruction compiler outputs: source semantic, lane routing and metadata match")
        # Compile independent arithmetic source expressions, not decoder-generated
        # bytes. The affine permutation covers all 256 selector strings on
        # each side once per input semantic; each pair is a different program.
        variants=tuple(itertools.product("xyzw",repeat=4))
        sample=(1/8,3/8,5/8,7/8)
        partial=0
        for sem,label in (("COLOR0","col0"),("TEXCOORD0","tex0")):
            for i,left in enumerate(variants):
                lhs="".join(left);rhs="".join(variants[(i*73+19)%256])
                f.write_text(f"float4 main(float4 c : {sem}) : COLOR0 {{ return c.{lhs}*c.{rhs}; }}\n")
                b,meta=compiled(cc,f,"fp",root)
                if meta!=fpmeta(label,lhs+rhs):
                    raise ValueError(f"MUL metadata mismatch: {sem}.{lhs}*{rhs}")
                coord=() if label=="col0" else (0x00040b40,int(all(c in "xy" for c in lhs+rhs)))
                p=bind(words(0x000408e4,1,*coord,0x00041d60,0x02000440),b)
                expected=tuple(sample["xyzw".index(a)]*sample["xyzw".index(b)] for a,b in zip(lhs,rhs))
                if not isinstance(p,MultiplyProgram) or p.source!=label or p.evaluate(sample)!=expected:
                    raise ValueError(f"MUL compiler oracle mismatch: {sem}.{lhs}*{rhs}")
                partial+=p.defined_mask!=15
        print(f"512 genuine MOV+MUL compiler outputs: independent operands, metadata and arithmetic match; {partial} partial MOV")
        for name,semantic,expression in (("sum_input","col0","xzzzzyzw"),("sum_partial","tex0","xyxyyxyx")):
            b,m=compiled(cc,HERE/(name+".fcg"),"fp",root)
            assert b==raw(name) and m==fpmeta(semantic,expression),name
        partial=0
        for sem,label in (("COLOR0","col0"),("TEXCOORD0","tex0")):
            for i,left in enumerate(variants):
                lhs="".join(left);rhs="".join(variants[(i*73+19)%256])
                f.write_text(f"float4 main(float4 c : {sem}) : COLOR0 {{ return c.{lhs}+c.{rhs}; }}\n")
                b,meta=compiled(cc,f,"fp",root)
                if meta!=fpmeta(label,lhs+rhs):
                    raise ValueError(f"ADD metadata mismatch: {sem}.{lhs}+{rhs}")
                coord=() if label=="col0" else (0x00040b40,int(all(c in "xy" for c in lhs+rhs)))
                p=bind(words(0x000408e4,1,*coord,0x00041d60,0x02000440),b)
                expected=tuple(sample["xyzw".index(a)]+sample["xyzw".index(b)] for a,b in zip(lhs,rhs))
                if not isinstance(p,AddProgram) or p.source!=label or p.evaluate(sample)!=expected:
                    raise ValueError(f"ADD compiler oracle mismatch: {sem}.{lhs}+{rhs}")
                partial+=p.defined_mask!=15
        print(f"512 genuine MOV+ADD compiler outputs and 2 additional fixtures: operands, metadata, arithmetic match; {partial} partial MOV")
if __name__=="__main__":main()
