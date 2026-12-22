"""Independent Cg compilation and source-value test. No copied upstream compiler in distribution."""
from pathlib import Path
from prepare import prefix
from oracle import compile_raw
import itertools, struct, subprocess, sys, tempfile
def main():
    cc,probe,emit=sys.argv[1:]
    probe=str(Path(probe).resolve());emit=str(Path(emit).resolve());here=Path(__file__).resolve().parent
    a=(-2.,3.,-.25,4.);b=(.5,-4.,8.,-2.)
    bits=lambda f:struct.unpack(">I",struct.pack(">f",f))[0]
    with tempfile.TemporaryDirectory() as td:
        tmp=Path(td);src=tmp/"fixture.vcg";obj=tmp/"shader.vpo";cmd=tmp/"prefix.cmd"
        for name in ("minimum","maximum","bounds","bound_pos","mixed_bound"):
            code=compile_raw(cc,here/(name+".vcg"),obj,(48,64,96))
            if code!=bytes.fromhex((here/(name+".hex")).read_text()):raise ValueError("upstream byte mismatch: "+name)
            print(f"{name}: all {len(code)} independent compiler bytes match")
        base=(here/"identity.vcg").read_text(); count=0
        def generate(expression):
            src.write_text(base.replace("q = b.xyzw;","q = "+expression+";"))
            cmd.write_bytes(prefix(compile_raw(cc,src,obj,(32,48,64,80,96,112,128))))
        def verify(expression,values):
            generate(expression)
            raw=subprocess.check_output([probe,"--probe",str(cmd)],text=True)
            if [int(x,16) for x in raw.split()]!=[bits(x) for x in values]:
                raise ValueError(expression+" violates independent source values")
        for sw in itertools.product(range(4),repeat=4):
            rw=sw[2:]+sw[:2]; ls="".join("xyzw"[i] for i in sw);rs="".join("xyzw"[j] for j in rw)
            for op,fn in (("min",min),("max",max)):
                for neg in (False,True):
                    expr=op+"(b."+ls+","+("-" if neg else "")+"a."+rs+")"
                    verify(expr,[fn(b[i],(-a[j] if neg else a[j])) for i,j in zip(sw,rw)]);count+=1
        print(f"{count} independently compiled swizzled/signed Cg MIN/MAX programs, all four results matched")
        verify("max(min(a+b,b)*b,b.yxzw)",[max(min(x+y,y)*y,z) for x,y,z in zip(a,b,(b[1],b[0],b[2],b[3]))])
        print("mixed ADD/MIN/MUL/MAX program passed")
        generate("dot(a.xyz,b.xyz)")
        failure=subprocess.run([emit,"--minmax",str(cmd)],text=True,capture_output=True)
        if failure.returncode!=1 or failure.stdout or "only vector MOV/MUL/ADD/MIN/MAX" not in failure.stderr:
            raise ValueError("unsupported real DP3 not rejected")
        print("compiler-generated DP3 rejected with no partial shader output")
if __name__=="__main__":main()
