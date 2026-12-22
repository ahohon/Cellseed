"""Exact-grid DP3 independent bounded CPU/Vulkan tests, including all swizzle pairs."""
from itertools import product
from pathlib import Path
import math
import random
import sys
import tempfile

from fixtures import make,words,inst_words,swizzle_operand
from fp import bind,decode_dp3_instruction,Unsupported,Dot3Program
from replay import execute

IDENT=(0,1,2,3)
def mov(lanes,mask=15,tex=False):
    return inst_words((0x01008000 if tex else 0x01002000)|(mask<<9),0x1c9c0001|swizzle_operand(lanes),
                      0x0001c800,0x3fe1c800)
def dp3(lhs=IDENT,rhs=IDENT,mask=15,end=True):
    return inst_words(0x05000000 | (mask<<9)|int(end),0x1c9c0000|swizzle_operand(lhs),
                      swizzle_operand(rhs),0x0001c800)
def rejected(call):
    try:call()
    except Unsupported:return
    raise AssertionError("unsupported DP3 accepted")

def make_draws(root, original=None):
    make(root)
    # First draw uses the same canonical partial-x shape as the actual public
    # instruction; if external bytes are supplied, set only its LAST.
    observed=dp3(mask=1) if original is None else bytes([original[0],original[1]|1])+original[2:]
    cases=(
      ("dot_original_shape",mov((0,2,2,1)),observed,lambda x,y:(x*x,0,0,y)),
      ("dot_product",mov((0,2,2,1)),dp3(IDENT,(3,1,2,0)),lambda x,y:(x*y,)*4),
      ("dot_partial_inputs",mov((0,2,2,2),3),dp3((0,1,1,3),(0,1,1,2)),lambda x,y:(x*x,)*4),
      ("dot_partial_mask",mov((2,0,2,1),14),dp3((1,2,2,0),(1,2,2,0),1),lambda x,y:(x*x,x,0,y)),
      ("dot_tex_varying",mov((0,2,2,1),tex=True),dp3(mask=1),lambda x,y:(y*y,0,0,x)),
    )
    for name,first,second,golden in cases:
        b=root/(name+".bind");m=root/(name+".bin")
        tex=name=="dot_tex_varying"
        coord=(0x00040b40,0) if tex else ()
        b.write_bytes(words(0x000408e4,257,*coord,0x00041d60,0x02000440))
        local=b"\xcd"*256+first+second
        m.write_bytes(local);p=bind(b.read_bytes(),local)
        assert isinstance(p,Dot3Program)
        samples=[(x/8,y/8,0,1) for y in (1,3,5,7) for x in (1,3,5,7)]
        expected=bytes(math.floor(c*255+0.5) for x,y,_,_ in samples for c in golden(x,y))
        # Values are dyadic; independent scalar source expression above is not
        # computed from the decoder's metadata.
        assert bytes(math.floor(c*255+0.5) for v in samples for c in p.evaluate((v[1],v[0],v[2],v[3]) if tex else v))==expected
        yield name,b,m,expected

def gpu_draws(root,args,original=None):
    checked=0
    for name,b,m,expected in make_draws(root,original):
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,m,worker=args[0],compiler=args[1],validator=args[2],cpu=len(args)==4)
            assert rgba==expected
            print(f"{name}: 16/16 exact GPU readback; {diag.strip()}")
        checked+=16
    assert checked==80
    return checked

def test(root,args):
    checked=gpu_draws(root,args)
    # Canonical full-register dot3, all independent swizzle pairs including
    # ignored w swizzle. Signed dyadic values have exact product and sums.
    register=(-0.5,0.25,1.125,-1.75)
    lanes=tuple(product(range(4),repeat=4))
    table=tuple(tuple(a*b for b in register) for a in register)
    for lhs,rhs in product(lanes,repeat=2):
        op=decode_dp3_instruction(dp3(lhs,rhs),end=True)
        reference=table[lhs[0]][rhs[0]]+table[lhs[1]][rhs[1]]+table[lhs[2]][rhs[2]]
        assert op.lhs==lhs and op.rhs==rhs and op.execute(register)==(reference,)*4
    for mask in range(1,16):
        for lhs,rhs in ((IDENT,IDENT),((3,2,1,0),(1,0,3,2)),((0,0,0,3),(1,1,1,2))):
            op=decode_dp3_instruction(dp3(lhs,rhs,mask),end=True)
            result=sum(register[lhs[i]]*register[rhs[i]] for i in range(3))
            assert op.execute(register)==tuple(result if mask&(1<<i) else register[i] for i in range(4))
    rng=random.Random(6103)
    for _ in range(16384):
        sample=tuple(rng.randint(-512,512)/256 for _ in range(4))
        lhs,rhs=tuple(rng.randrange(4) for _ in range(4)),tuple(rng.randrange(4) for _ in range(4))
        mask=rng.randrange(1,16)
        op=decode_dp3_instruction(dp3(lhs,rhs,mask),end=True)
        reference=sample[lhs[0]]*sample[rhs[0]]+sample[lhs[1]]*sample[rhs[1]]+sample[lhs[2]]*sample[rhs[2]]
        expected=tuple(reference if mask&(1<<i) else sample[i] for i in range(4))
        assert op.execute(sample)==expected
    # Exact domain extremes and untouched lanes; non-grid/undefined reads fail.
    for sample,wanted in (((2,2,2,9),12),((-2,-2,-2,99),12),((1/256,-1/256,2,9),4+2/65536)):
        op=decode_dp3_instruction(dp3(mask=1),end=True)
        assert op.execute(sample)==(wanted,*sample[1:])
    for value in (None,float("nan"),float("inf"),2.00001,0.1,1e300):
        bad=[0,0,value,1]
        rejected(lambda:decode_dp3_instruction(dp3(),end=True).execute(bad))
        assert bad[0]==bad[1]==0 and bad[2] is value and bad[3]==1 # no partial register mutation

    # Every singleton mutation, with legal swizzle and nonempty mask variants
    # identified by primary word-field positions, independently of parser.
    words0=[0x05000201,0x1c9dc800,0x0001c800,0x0001c800]
    valid=invalid=0
    for index in range(4):
        for shift in range(32):
            changed=words0.copy();changed[index]^=1<<shift
            data=inst_words(*changed)
            accepted=(index==0 and 10<=shift<=12) or (index in (1,2) and 9<=shift<=16)
            if accepted:
                decode_dp3_instruction(data,end=True);valid+=1
            else:
                rejected(lambda:decode_dp3_instruction(data,end=True));invalid+=1
    assert (valid,invalid)==(19,109)
    fifo=words(0x000408e4,257,0x00041d60,0x02000440)
    first=mov((0,2,2,2),3);base=b"\xcd"*256+first
    # Both active source lanes may be partial, but any undefined live read
    # or uninitialized final lane fails before shader compilation.
    rejected(lambda:bind(fifo,base+dp3((0,2,1,0),(1,0,0,0))))
    rejected(lambda:bind(fifo,base+dp3((0,1,0,0),(1,0,3,0))))
    rejected(lambda:bind(fifo,base+dp3((0,1,0,0),(1,0,0,0),1)))
    rejected(lambda:bind(fifo,base+dp3((0,1,0,0),(1,0,0,0),15,False)))
    # TEX0 varying is separate from texture fetch. Partial input mask must
    # govern coord-control validation, including ignored DP3 fourth lanes.
    texfifo=words(0x000408e4,257,0x00040b40,1,0x00041d60,0x02000440)
    partial=b"\xcd"*256+mov((0,1,2,3),3,tex=True)+dp3((0,1,0,3),(1,0,1,2))
    tex=bind(texfifo,partial)
    assert tex.evaluate((.125,.25,999,999))==(.09375,)*4
    rejected(lambda:bind(words(0x000408e4,257,0x00040b40,0,0x00041d60,0x02000440),partial))
    for n in range(16):
        rejected(lambda:decode_dp3_instruction(dp3()[:n],end=True))
        rejected(lambda:bind(fifo,base+dp3()[:n]))
    print(f"FP DP3: {checked}/{checked} CPU reference pixels, 65536 independent swizzle pairs, 45 mask cases, 16384 signed grid samples, 109 invalid singleton mutations + domain/liveness/truncation controls PASS")

if __name__=="__main__":
    if len(sys.argv) not in (1,4,5):raise SystemExit("test_dp3.py [worker compiler validator [--require-cpu]]")
    with tempfile.TemporaryDirectory() as d:test(Path(d),sys.argv[1:])
