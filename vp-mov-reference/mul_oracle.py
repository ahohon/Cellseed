"""Compare our arithmetic decoder to authored Cg and a separately built public compiler."""
from pathlib import Path
import itertools, struct, subprocess, sys, tempfile
from oracle import compile_raw
from prepare import prefix

def main():
    cc,probe,emit=sys.argv[1:]
    probe=str(Path(probe).resolve());emit=str(Path(emit).resolve())
    here=Path(__file__).resolve().parent
    a=(-2.,3.,-.25,4.);b=(.5,-4.,8.,-2.)
    bits=lambda f:struct.unpack(">I",struct.pack(">f",f))[0]
    with tempfile.TemporaryDirectory() as td:
        tmp=Path(td);src=tmp/"fixture.vcg";obj=tmp/"fixture.vpo";cmd=tmp/"fixture.cmd"
        for name in ("product","signed","self","chain"):
            raw=compile_raw(cc,here/(name+".vcg"),obj,(32,48,64))
            if raw!=bytes.fromhex((here/(name+".hex")).read_text()):raise ValueError("unexpected upstream binary: "+name)
            print(name+": matched all "+str(len(raw))+" compiled bytes")
        template=(here/"identity.vcg").read_text()
        # Sweep every swizzle on the first input, independently permute the second;
        # include both signs. The expected four numbers come directly from Cg.
        count=0
        for perm in itertools.product(range(4),repeat=4):
            sw="".join("xyzw"[i] for i in perm); right=perm[1:]+perm[:1]
            rw="".join("xyzw"[i] for i in right)
            for negate in (False,True):
                sign="-" if negate else ""
                expr=sign+"b."+sw+" * a."+rw
                src.write_text(template.replace("q = b.xyzw;","q = "+expr+";"))
                cmd.write_bytes(prefix(compile_raw(cc,src,obj,(32,48,64,80))))
                raw=subprocess.check_output([probe,"--probe",str(cmd)],text=True)
                actual=[int(field,16) for field in raw.split()]
                expected=[bits((-1 if negate else 1)*b[i]*a[j]) for i,j in zip(perm,right)]
                if actual!=expected:raise ValueError(expr+" expected "+str(expected)+" got "+str(actual))
                count+=1
        print(str(count)+" independently compiled Cg expressions: all four arithmetic lanes match")
        src.write_text(template.replace("q = b.xyzw;","q = b * (-a);"))
        cmd.write_bytes(prefix(compile_raw(cc,src,obj,(48,))))
        expected=[bits(-x*y) for x,y in zip(a,b)]
        actual=[int(x,16) for x in subprocess.check_output([probe,"--probe",str(cmd)],text=True).split()]
        if actual!=expected:raise ValueError("negated second operand disagrees with source")
        print("separately compiled negated second source/R0 confirmed")
        src.write_text(template.replace("q = b.xyzw;","q = a + b;"))
        cmd.write_bytes(prefix(compile_raw(cc,src,obj,(32,48,64,80))))
        failure=subprocess.run([emit,"--mov-mul",str(cmd)],text=True,capture_output=True)
        if failure.returncode!=1 or failure.stdout or "only vector MOV/MUL" not in failure.stderr:
            raise ValueError("unsupported upstream ADD not rejected")
        print("compiler-generated ADD rejected; no partial GLSL")
if __name__=="__main__":main()
