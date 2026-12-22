"""Independent framebuffer and automatic binding tests; does not pass individual vertex shaders to replay."""
import struct, sys, tempfile
from pathlib import Path
from replay import run, export

def golden(ids):
    # Explicit palette from the authored ARGB resource, in readback channel order.
    palette=(bytes.fromhex("c014ef31"),bytes.fromhex("f281078c"),bytes.fromhex("65ee3ed5"),bytes.fromhex("28479904"))
    return b"".join(b"\0"*4 if i<0 else palette[i] for i in ids)

def main():
    worker,captures,compiler,validator=sys.argv[1:5];root=Path(captures);cpu=sys.argv[5:]==["--require-cpu"]
    if sys.argv[5:] not in ([],["--require-cpu"]):raise SystemExit(2)
    kwargs=dict(worker=worker,compiler=compiler,validator=validator,cpu=cpu)
    orig=golden((0,0,1,-1,0,0,-1,-1,2,-1,-1,-1,-1,-1,-1,-1))
    bound=golden((-1,-1,-1,-1,-1,-1,-1,-1,0,0,1,-1,2,-1,-1,-1))
    swap=golden((-1,-1,-1,2,-1,-1,2,2,-1,1,0,0,1,1,0,0))
    frames,stats,device=run(root/"fifo.bin",root/"vertices.bin",root/"texture.bin",**kwargs)
    if stats!=(3,7,3):raise AssertionError(stats)
    want=[(0,0,orig),(0,0,orig),(4,1,bound),(0,0,orig),(4,1,bound),(0,2,swap),(0,2,swap)]
    if frames!=want:raise AssertionError("ordering, persistence, overwritten slot or GPU pixels disagree")
    alt,stats2,_=run(root/"different-start.bin",root/"vertices.bin",root/"texture.bin",**kwargs)
    want[3]=(4,1,bound)
    if alt!=want or stats!=stats2:raise AssertionError("one-word alternate START changed wrong draws")
    again,stats3,_=run(root/"reuploads.bin",root/"vertices.bin",root/"texture.bin",**kwargs)
    if stats3!=(4,4,2) or again!=[(0,0,orig),(4,0,orig),(0,1,swap),(0,0,orig)]:
        raise AssertionError("cache keyed by start slot or version instead of actual bytecode")
    with tempfile.TemporaryDirectory() as td:
        folder=Path(td)/"out";export(frames,folder)
        for i,(_,_,raw) in enumerate(frames):
            if (folder/f"draw-{i:02}.rgba").read_bytes()!=raw:raise AssertionError("wrong exported capture")
        bad=Path(td)/"invalid-tail.bin";bad.write_bytes((root/"fifo.bin").read_bytes()+struct.pack(">3I",0x81e9c,4,4))
        try:run(bad,root/"vertices.bin",root/"texture.bin",**{**kwargs,"compiler":str(Path(td)/"must-not-be-run")})
        except RuntimeError as e:
            if "incomplete" not in str(e):raise
        else:raise AssertionError("bad upload tail did not suppress complete batch")
        try:run(root/"fifo.bin",root/"vertices.bin",root/"texture.bin",**{**kwargs,"compiler":str(Path(td)/"does-not-exist")})
        except FileNotFoundError:pass
        else:raise AssertionError("missing compiler must not fall back to fixed or software vertex output")
    print(device);print("two complete guest streams x 7 draws x 16 exact GPU/CPU/explicit RGBA pixels; 3 vertex compilations per stream")
    print("third guest stream: 4 uploads/4 draws/2 compiled modules; repeated bytes in another slot and restored after overwrite correctly reuse code")
    print("sole mutated START slot changed exactly draw 3; slot 0 replacement yielded new shader; invalid tail failed before compiler call")
if __name__=="__main__":main()
