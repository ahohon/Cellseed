"""A separate public compiler generates every program; compare authored ADD expressions directly."""
from pathlib import Path
from prepare import prefix
from oracle import compile_raw
import itertools, struct, subprocess, sys, tempfile
def main():
    cc,probe,emit=sys.argv[1:]
    probe=str(Path(probe).resolve());emit=str(Path(emit).resolve())
    srcdir=Path(__file__).resolve().parent
    a=(-2.,3.,-.25,4.);b=(.5,-4.,8.,-2.)
    bits=lambda f:struct.unpack(">I",struct.pack(">f",f))[0]
    with tempfile.TemporaryDirectory() as td:
        tmp=Path(td);src=tmp/"fixture.vcg";obj=tmp/"shader.vpo";cmd=tmp/"prefix.cmd"
        for name in ("sum","difference","add_chain","offset"):
            code=compile_raw(cc,srcdir/(name+".vcg"),obj,(48,64))
            if code!=bytes.fromhex((srcdir/(name+".hex")).read_text()):raise ValueError("byte mismatch: "+name)
            print(f"{name}: all {len(code)} independent compiler bytes match")
        base=(srcdir/"identity.vcg").read_text(); count=0
        for lanes in itertools.product(range(4),repeat=4):
            second=lanes[2:]+lanes[:2]
            sw="".join("xyzw"[i] for i in lanes);rw="".join("xyzw"[j] for j in second)
            for sign in ("+","-"):
                expression="b."+sw+sign+"a."+rw
                src.write_text(base.replace("q = b.xyzw;","q = "+expression+";"))
                cmd.write_bytes(prefix(compile_raw(cc,src,obj,(32,48,64,80))))
                raw=subprocess.check_output([probe,"--probe",str(cmd)],text=True)
                actual=[int(x,16) for x in raw.split()]
                expected=[bits(b[i]+(a[j] if sign=="+" else -a[j])) for i,j in zip(lanes,second)]
                if expected!=actual:raise ValueError(expression+" violates independent source values")
                count+=1
        print(f"{count} independent Cg ADD/subtraction expressions; all four components matched")
        src.write_text(base.replace("q = b.xyzw;","q = max(a,b);"))
        cmd.write_bytes(prefix(compile_raw(cc,src,obj,(32,48,64,80))))
        failure=subprocess.run([emit,"--mov-mul-add",str(cmd)],text=True,capture_output=True)
        if failure.returncode!=1 or failure.stdout or "only vector MOV/MUL/ADD" not in failure.stderr:
            raise ValueError("real MAX did not fail cleanly")
        print("compiler-generated MAX rejected with empty shader output")
if __name__=="__main__":main()
