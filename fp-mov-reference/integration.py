import struct,sys,tempfile
from pathlib import Path
from replay import execute
from fp import Unsupported
from fixtures import NAMES,make

def golden(name):
    # At (x,y) the authored VP's COL0 = (X,Y,0,1), TEX0 = (Y,X,0,1).
    # X/Y = (1,3,5,7)/8; float-to-RGBA8 gives exactly this table, independently of the decoders.
    levels=(32,96,159,223);pixels=[]
    for y in levels:
        for x in levels:
            p={"identity":(x,y,0,255),"swapped":(255,0,x,y),"repeat":(0,0,x,y),
               "tex_xyxy":(y,x,y,x),"tex_wzyx":(255,0,x,y),
               "alternate_col":(y,x,0,255),"alternate_tex":(x,x,x,x)}[name]
            # TEX0.wzyx = (1,0,X,Y), intentionally matching COL0.wzxy for this VP.
            pixels.extend(p)
    return bytes(pixels)
def main():
    worker,cc,val=sys.argv[1:4];cpu=sys.argv[4:]==["--require-cpu"]
    if sys.argv[4:] not in ([],["--require-cpu"]):raise ValueError("unexpected option")
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);make(d);results=[]
        for name in NAMES:
            rgba,p,diag=execute(d/"vp.bin",d/(name+".bind"),d/"local.bin",worker=worker,compiler=cc,validator=val,cpu=cpu)
            assert rgba==golden(name),name
            results.append(rgba);print(f"{name}: GPU=software=explicit golden 16/16, source {p.source}, lanes {p.lanes}")
        assert len(set(results))==4
        for binding,reference in (("identity","alternate_col"),("tex_xyxy","alternate_tex")):
            rgba,_,_=execute(d/"vp-alt.bin",d/(binding+".bind"),d/"local.bin",worker=worker,compiler=cc,validator=val,cpu=cpu)
            assert rgba==golden(reference) and rgba not in results,reference
            results.append(rgba);print(f"changed VP + unchanged {binding} FP: 16/16 matches {reference}")
        assert len(set(results))==6
        # Just change FP_ADDRESS in a command file; host executable / shaders / environment unchanged.
        a=(d/"identity.bind").read_bytes();b=(d/"swapped.bind").read_bytes()
        assert sum(x!=y for x,y in zip(a,b))==1 and results[0]!=results[1]
        bad=bytearray((d/"local.bin").read_bytes());bad[257]^=1;(d/"bad.bin").write_bytes(bad)
        try:execute(d/"vp.bin",d/"identity.bind",d/"bad.bin",worker="/missing",compiler="/missing",validator="/missing")
        except Unsupported:pass
        else:raise AssertionError("invalid guest memory reached compiler")
        print(diag.strip());print("7 runs, exact 112/112 RGBA8; 6 distinct readbacks, one independently predicted equivalence")
if __name__=="__main__":main()
