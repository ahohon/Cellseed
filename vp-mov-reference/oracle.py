"""Optional reproducibility/differential check with separately installed PSL1GHT rsx-cgc."""
import itertools
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from prepare import prefix

def compile_raw(cc, src, dest, lengths=(32,)):
    subprocess.run([cc,"-quiet","-profile","rsx_vp","-bin","-o",str(dest),str(src)],check=True,
                   stdout=subprocess.DEVNULL)
    b=dest.read_bytes()
    magic,version,profile,size,offset,n=struct.unpack_from(">IHHIII",b)
    if (magic,version,profile,size)!=(0x52535853,1,1,len(b)) or offset<64 or offset%16 or n not in lengths or offset+n>len(b):
        raise ValueError("unexpected upstream vertex candidate")
    return b[offset:offset+n]

def main():
    cc=sys.argv[1]
    here=Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory() as td:
        tmp=Path(td)
        for name in ("identity","original"):
            raw=compile_raw(cc,here/(name+".vcg"),tmp/(name+".vpo"))
            if raw != bytes.fromhex((here/(name+".hex")).read_text()):
                raise ValueError("upstream microcode disagrees with " + name)
            print(name+": upstream compiler matched all 32 microcode bytes")
        if len(sys.argv)==3:
            emit=str(Path(sys.argv[2]).resolve())
            base=(here/"identity.vcg").read_text()
            for xyzw in itertools.product("xyzw",repeat=4):
                sw="".join(xyzw)
                src=tmp/"sweep.vcg"; src.write_text(base.replace("a.xyzw","a."+sw))
                raw=compile_raw(cc,src,tmp/"sweep.vpo")
                cmd=tmp/"sweep.cmd"; cmd.write_bytes(prefix(raw))
                text=subprocess.check_output([emit,str(cmd)],text=True)
                for d,s in zip("xyzw",xyzw):
                    if "out0."+d+"=in0."+s+";" not in text:
                        raise ValueError("upstream source swizzle not preserved: "+sw)
            print("256 independently compiled Cg input swizzles -> expected component routes")
            src=tmp/"unsupported.vcg"
            src.write_text(base.replace("p = a.xyzw;","p = a*a;"))
            cmd=tmp/"unsupported.cmd";cmd.write_bytes(prefix(compile_raw(cc,src,tmp/"unsupported.vpo")))
            failure=subprocess.run([emit,str(cmd)],text=True,capture_output=True)
            if failure.returncode!=1 or failure.stdout or "only vector MOV" not in failure.stderr:
                raise ValueError("unsupported compiler-generated MUL did not fail cleanly")
            print("compiler-generated MUL rejected with no partial shader output")

if __name__=="__main__": main()
