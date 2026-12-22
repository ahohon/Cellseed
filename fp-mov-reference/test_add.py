"""Independent compiler fixtures, exhaustive lane pairs, bounded TEX+ADD Vulkan."""
from itertools import product
import sys,tempfile
from pathlib import Path
from fp import bind,AddProgram,TextureProgram,Unsupported
from fixtures import make,raw,add,words
from replay import execute

PALETTE=((20,16,40,55),(100,24,7,90),(17,38,99,47),(113,105,55,3))


def golden(name,palette=PALETTE):
    if name=="sum_input":
        levels=(32,96,159,223)
        return bytes(c for y in levels for x in levels for c in (x,y,0,255))
    ids="0022002211331133" if name=="fetch_sum" else "0011001122332233"
    result=bytearray()
    for i in ids:
        r,g,b,a=palette[int(i)]
        result.extend((r+a,g+b,b+g,a+r) if name=="fetch_sum" else (b+a,r+g,a+r,g+b))
    return bytes(result)


def patch(data,off,replacement):return data[:off]+replacement+data[off+len(replacement):]


def reject(fifo,code):
    try:bind(fifo,code)
    except Unsupported:return
    raise AssertionError('unexpected ADD profile accepted')


def run(root,args):
    make(root)
    memory=(root/'sum-input.bin').read_bytes();tex=(root/'sum-texture.bin').read_bytes()
    assert memory[256:288]==raw('sum_input') and memory[512:544]==raw('sum_partial')
    for name,file in (('sum_input','sum-input.bin'),('fetch_sum','sum-texture.bin'),('fetch_yx_sum','sum-texture.bin')):
        cmd=root/(name+'.bind');local=root/file
        p=bind(cmd.read_bytes(),local.read_bytes())
        expected=golden(name)
        assert isinstance(p,TextureProgram if name.startswith('fetch') else AddProgram)
        values=[]
        for j in (1,3,5,7):
            for i in (1,3,5,7):
                x,y=i/8,j/8
                if p.source=='tex0':x,y=y,x
                values.extend(p.evaluate((x,y,0,1)))
        assert bytes(int(c*255+0.5) for c in values)==expected,name
        if args:
            worker,cc,val=args[:3]
            rgba,_,diag=execute(root/'vp.bin',cmd,local,worker=worker,compiler=cc,validator=val,cpu=len(args)==4)
            assert rgba==expected
            print(f'{name}: 16/16 Vulkan and independent integer golden, {diag.strip()}')
    # Partial MOV genuine compiler code, with .xy defined and .zw unread.
    partial=(root/'sum_partial.bind').read_bytes()
    p=bind(partial,memory);assert isinstance(p,AddProgram) and p.defined_mask==3
    assert p.evaluate((.125,.375,999,999))==(.5,)*4
    assert 'vec4 r0;r0.xy=tex0.xy;' in p.glsl()
    for invalid in ((2,1,0,1),(3,1,0,1)):
        reject(partial,patch(memory,528,add(invalid,(1,0,1,0))))
        reject(partial,patch(memory,528,add((0,1,0,1),invalid)))

    fifo=(root/'sum_input.bind').read_bytes();sample=(.125,.375,.625,.875)
    lanes=tuple(product(range(4),repeat=4))
    table=tuple(tuple(a+b for b in sample) for a in sample)
    for lhs,rhs in product(lanes,repeat=2):
        p=bind(fifo,patch(memory,272,add(lhs,rhs)))
        assert isinstance(p,AddProgram) and p.lhs==lhs and p.rhs==rhs
        assert p.evaluate(sample)==tuple(table[a][b] for a,b in zip(lhs,rhs))
        left=''.join('xyzw'[i] for i in lhs);right=''.join('xyzw'[i] for i in rhs)
        assert f'target=r0.{left}+r0.{right};' in p.glsl()
    # Signed finite arbitrary input arithmetic (not UNORM render values).
    p=bind(fifo,memory)
    assert p.evaluate((-.125,.5,.25,-.25))==(.125,.75,.5,0)
    for bad in (float('nan'),float('inf'),1e300):
        try:p.evaluate((bad,0,0,0))
        except Unsupported:pass
        else:raise AssertionError('nonfinite arithmetic accepted')
    # Distinguish representable ADD rounding at ties and cancellation.
    p=bind(fifo,patch(memory,272,add((0,1,2,3),(1,3,0,2))))
    assert p.evaluate((1.0,2**-24,-1.0,-2**-24))==(1.0,0.0,0.0,-1.0)

    # Mutate just a texture byte; explicit independent palette follows, not
    # shader data. Shader bytes, binding and other data unchanged.
    tcmd=(root/'fetch_sum.bind').read_bytes();changed=patch(tex,5,b'\x11')
    path=root/'sum-altered.bin';path.write_bytes(changed)
    palette=((17,16,40,55),)+PALETTE[1:]
    expected=golden('fetch_sum',palette)
    p=bind(tcmd,changed)
    got=bytes(int(c*255+0.5) for j in (1,3,5,7) for i in (1,3,5,7) for c in p.evaluate((j/8,i/8,0,1)))
    assert got==expected and got!=golden('fetch_sum')
    if args:
        worker,cc,val=args[:3]
        rgba,_,diag=execute(root/'vp.bin',root/'fetch_sum.bind',path,worker=worker,compiler=cc,validator=val,cpu=len(args)==4)
        assert rgba==expected
        print(f'changed guest image ADD: 16/16 Vulkan and independent integer golden, {diag.strip()}')

    checked=0
    for pos in range(16):
        for bit in (1<<j for j in range(8)):
            if (pos,bit)==(2,1) or (pos in (4,8) and bit!=1) or (pos in (7,11) and bit==1):
                continue
            # ADD->MOV is a single opcode bit, but source1 differs from the
            # canonical inactive operand except where both happen to be identity.
            reject(fifo,patch(memory,272+pos,bytes([memory[272+pos]^bit])))
            reject(tcmd,patch(tex,528+pos,bytes([tex[528+pos]^bit])))
            checked+=2
    for limit in range(272,288):reject(fifo,memory[:limit])
    for limit in range(528,544):reject(tcmd,tex[:limit])
    # Existing TEX + MOV identity second source on its own is now valid ADD
    # after opcode mutation if the declared second source is canonical R0.
    old=(root/'texture.bin').read_bytes();new=patch(old,530,bytes([old[530]^2]))
    p=bind((root/'fetch_bgra.bind').read_bytes(),new)
    assert p.add_rhs==(0,1,2,3) and p.mul_rhs is None
    print(f'FP ADD: 64/64 CPU golden, 65,536 swizzle pairs, {checked} invalid single-bit mutations rejected and partial-lane bounds')

if __name__=='__main__':
    if len(sys.argv) not in (1,4,5) or len(sys.argv)==5 and sys.argv[4]!='--require-cpu':raise SystemExit('test_add.py [worker compiler validator [--require-cpu]]')
    with tempfile.TemporaryDirectory() as td:run(Path(td),sys.argv[1:])
