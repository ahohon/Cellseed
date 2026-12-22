"""Bounded D8RGB888 TEX/MOV draws; no packed-format arithmetic precision claim."""
import pathlib
import sys
import tempfile
from fixtures import make,words
from fp import bind,Unsupported
from replay import execute
from test_tex import patch,check_invalid

def test(root,args):
    make(root)
    local=(root/"texture.bin").read_bytes()
    # Four guest dummy bytes intentionally differ. ARGB8 would route those to alpha.
    mem=local
    state=lambda data:patch(data,8,words(0x0001be29))
    palette=[bytes.fromhex(c) for c in ("c014efff","f28107ff","65ee3eff","284799ff")]
    for name, permutation, pattern in (
        ("fetch",(0,1,2,3),"0022002211331133"),
        ("fetch_bgra",(2,1,0,3),"0022002211331133"),
        ("fetch_yx_bgra",(2,1,0,3),"0011001122332233")):
        b=root/(name+".bind"); fifo=state(b.read_bytes())
        b.write_bytes(fifo)
        p=bind(fifo,mem)
        assert p.dummy_rgb888
        expected=b"".join(bytes(palette[int(i)][c] for c in permutation) for i in pattern)
        samples=[((2*y+1)/8,(2*x+1)/8,0,1) for y in range(4) for x in range(4)]
        assert bytes(round(c*255) for v in samples for c in p.evaluate(v))==expected
        img=root/"d8rgb888.bin";img.write_bytes(mem)
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,img,worker=args[0],compiler=args[1],validator=args[2],cpu=len(args)==4)
            assert rgba==expected
            print(f"{name} D8RGB888: 16/16 exact GPU readback; {diag.strip()}")
        changed=patch(mem,12,b"\xcc\xdd")
        # Bytes in first row padding must have no effect.
        assert [bind(fifo,changed).evaluate(v) for v in samples]==[p.evaluate(v) for v in samples]
        # High dummy byte flip cannot affect nearest output or routed alpha.
        flipped=bytearray(mem)
        for i in (4,8,16,20):flipped[i]^=255
        assert [bind(fifo,flipped).evaluate(v) for v in samples]==[p.evaluate(v) for v in samples]
        # Last packed word changes when its low byte does.
        changed=patch(mem,23,b"\xfe")
        assert bind(fifo,changed).evaluate((1,1,0,1))!=p.evaluate((1,1,0,1))
    # Arithmetic is explicitly refused even though the same opcode is legal for ARGB8.
    for name,filename in (("fetch_product","texture-arithmetic.bin"),("fetch_sum","sum-texture.bin")):
        path=root/(name+".bind")
        raw=(root/filename).read_bytes()
        assert bind(path.read_bytes(),raw) # positive ARGB8 witness
        check_invalid(state(path.read_bytes()),raw)
    for pos,bad in ((4,2),(8,0x1bf29),(8,0x19e29),(8,0x2be29),(16,0),(24,0),
                    (32,0x00100002),(32,0x00200008),(40,0),(48,0),(56,0)):
        check_invalid(patch(fifo,pos,words(bad)),mem)
    print("FP D8RGB888 TEX/MOV: 48/48 CPU reference pixels, dummy-byte, payload and 11 state + 2 arithmetic rejection controls PASS")

if __name__=="__main__":
    if len(sys.argv) not in (1,4,5):raise SystemExit("test_d8rgb888.py [worker compiler validator [--require-cpu]]")
    with tempfile.TemporaryDirectory() as d:test(pathlib.Path(d),sys.argv[1:])
