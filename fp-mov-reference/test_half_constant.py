"""Bounded two-H-MOV constant shader tests, including exact-half domain."""
from itertools import product
from pathlib import Path
import math
import struct
import sys
import tempfile

from fixtures import make,words,inst_words,swizzle_operand
from fp import bind,decode_half_constant,Unsupported,HalfConstantProgram
from replay import execute

FIRST=(1,1,0,0);SECOND=(0,0,1,1)
def literal(values):
    return inst_words(*(struct.unpack(">I",struct.pack(">f",v))[0] for v in values))
def program(first=FIRST,second=SECOND,mask1=6,mask2=9,values=(0,1,0,0)):
    return inst_words(0x01408000|mask1<<9,0x1c9c0001|swizzle_operand(first),0x0001c800,0x3fe1c800)+\
           inst_words(0x01400001|mask2<<9,0x1c9c0002|swizzle_operand(second),0x0001c800,0x0001c800)+literal(values)
def rejected(call):
    try:call()
    except Unsupported:return
    raise AssertionError("unsupported exact-half shader accepted")

def draws(root,args,original=None):
    make(root)
    cases=(
        ("half_static1_shape",program() if original is None else original,lambda x,y:(0,x,y,1)),
        ("half_constant_mutated",program(values=(.25,.75,0,0)),lambda x,y:(.25,x,y,.75)),
        ("half_mask_swizzle",program((1,0,3,2),(0,0,2,3),3,12,(0,1,.125,.875)),lambda x,y:(x,y,.125,.875)),
        ("half_overlapping_masks",program((1,0,1,0),SECOND,7,9,(.25,.75,0,0)),lambda x,y:(.25,y,x,.75)),
    )
    for name,code,golden in cases:
        b=root/(name+".bind");m=root/(name+".bin")
        b.write_bytes(words(0x000408e4,257,0x00040b40,1,0x00041d60,0x02000440))
        local=b"\xcd"*256+code;m.write_bytes(local);p=bind(b.read_bytes(),local)
        assert isinstance(p,HalfConstantProgram)
        samples=[(x/8,y/8,0,1) for y in (1,3,5,7) for x in (1,3,5,7)]
        expected=bytes(math.floor(c*255+.5) for x,y,_,_ in samples for c in golden(x,y))
        # VP dual emits TEX0.yx from input x,y; original shader source
        # expression (0,TEX0.y,TEX0.x,1) is independently authored above.
        assert bytes(math.floor(c*255+.5) for x,y,z,w in samples for c in p.evaluate((y,x,z,w)))==expected
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,m,worker=args[0],compiler=args[1],validator=args[2],cpu=len(args)==4)
            assert rgba==expected
            print(f"{name}: 16/16 exact GPU readback; {diag.strip()}")
    return 64

def test(root,args):
    checked=draws(root,args)
    varying=(.25,-.5,2,-4);values=(-.125,8,1.5,-2)
    lanes=tuple(product(range(4),repeat=4))
    for first,second in product(lanes,repeat=2):
        p=decode_half_constant(program(first,second,values=values))
        assert p.evaluate(varying)==(values[second[0]],varying[first[1]],varying[first[2]],values[second[3]])
    mask_count=0
    for m1,m2 in product(range(1,15),range(1,16)):
        raw=program(mask1=m1,mask2=m2,values=values)
        if m1|m2!=15:rejected(lambda:decode_half_constant(raw));continue
        p=decode_half_constant(raw)
        assert p.evaluate(varying)==tuple(values[SECOND[i]] if m2&(1<<i) else varying[FIRST[i]] for i in range(4))
        mask_count+=1
    assert mask_count==64
    p=decode_half_constant(program())
    good=bad=0
    # Actual bit pattern classification, not a second half-conversion
    # implementation. Exhaustively test every representable half encoding
    # as a runtime varying and as an embedded float32 literal.
    for bits in range(65536):
        v=struct.unpack(">e",struct.pack(">H",bits))[0]
        normal=1<=((bits>>10)&31)<=30 or bits==0
        raw=program(values=(v,1,0,0))
        if normal:
            assert p.evaluate((v,1,0,0))==(0,1,v,1)
            assert decode_half_constant(raw).evaluate((0,1,0,0))==(v,1,0,1)
            good+=1
        else:
            rejected(lambda:p.evaluate((v,1,0,0)))
            rejected(lambda:decode_half_constant(raw))
            bad+=1
    assert (good,bad)==(61441,4095)
    for v in (.1,1.0001,65505,1e100,-0.0,float("inf"),float("nan")):
        data=[v,1,0,0]
        rejected(lambda:p.evaluate(data))
        assert data[0] is v and data[1:]==[1,0,0]
    # Non-half float32 literal; active fail before execution, unused
    # literal and input lanes are never read and must not affect output.
    for v in (.1,1.0001,65505,-0.0,float("inf"),float("nan")):
        rejected(lambda:decode_half_constant(program(values=(v,1,0,0))))
        inert=decode_half_constant(program(values=(0,1,v,v)))
        assert inert.evaluate((.25,.5,v,v))==(0,.5,.25,1)
        assert "nan" not in inert.glsl() and "inf" not in inert.glsl()
    for m1,m2 in ((0,15),(15,0),(15,15),(6,0)):
        rejected(lambda:decode_half_constant(program(mask1=m1,mask2=m2)))
    # Ordinary BE float words are not the required halfword-swapped slot;
    # active 1.0 becomes a tiny non-half value and must fail atomically.
    wrong_endian=program()[:32]+struct.pack(">4f",0,1,0,0)
    rejected(lambda:decode_half_constant(wrong_endian))
    first=[0x01408c00,0x1c9c0a01,0x0001c800,0x3fe1c800]
    second=[0x01401201,0x1c9ca002,0x0001c800,0x0001c800]
    base=first+second;valid=invalid=0
    fifo=words(0x000408e4,257,0x00040b40,1,0x00041d60,0x02000440)
    for index in range(8):
        for shift in range(32):
            changed=base.copy();changed[index]^=1<<shift
            raw=inst_words(*changed)+literal((0,1,0,0))
            accepted=(index==0 and shift in (9,12)) or (index==4 and shift in (10,11)) or (index in (1,5) and 9<=shift<=16)
            if accepted:decode_half_constant(raw);valid+=1
            else:
                rejected(lambda:decode_half_constant(raw));invalid+=1
                rejected(lambda:bind(fifo,b"\xcd"*256+raw))
    assert (valid,invalid)==(20,236)
    for n in range(48):
        rejected(lambda:decode_half_constant(program()[:n]))
        rejected(lambda:bind(fifo,b"\xcd"*256+program()[:n]))
    rejected(lambda:bind(words(0x000408e4,257,0x00040b40,0,0x00041d60,0x02000440),b"\xcd"*256+program()))
    print(f"FP half constant MOV: {checked}/{checked} CPU reference pixels, 65536 swizzle pairs, {mask_count} defined mask pairs; 61441/4095 accepted/rejected half encodings in both input/literal routes, 236 invalid singleton mutations + domain/liveness/truncation PASS")

if __name__=="__main__":
    if len(sys.argv) not in (1,4,5):raise SystemExit("test_half_constant.py [worker compiler validator [--require-cpu]]")
    with tempfile.TemporaryDirectory() as d:test(Path(d),sys.argv[1:])
