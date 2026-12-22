"""Independent arithmetic goldens and exhaustive lane selection for terminal MUL."""
from fractions import Fraction
from itertools import product
import sys
import tempfile
from pathlib import Path

from fp import bind, Unsupported, MultiplyProgram, TextureProgram
from fixtures import make, mul, raw, words
from replay import execute

IDENTITY=(0, 1, 2, 3)
PALETTE=((192,20,239,49), (242,129,7,140), (101,238,62,213), (40,71,153,4))


def rgba8(values):
    # Independently calculated ideal normalized result: exact rational
    # arithmetic, no instruction decoding and no floating point conversion.
    return bytes(int(Fraction(v) * 255 + Fraction(1,2)) for v in values)


def input_golden(name):
    out = bytearray()
    for j in (1,3,5,7):
        for i in (1,3,5,7):
            x,y = Fraction(i,8),Fraction(j,8)
            if name=="square":          values=(x*x,y*y,0,1)
            elif name=="alt_square":    values=(y*y,x*x,0,1)
            elif name=="product":       values=(x,x*y,x*y,x)
            elif name=="tex_product":   values=(x*y,x*x,x*y,x*y)
            elif name=="tex2_mul":      values=(x*y,x*y,x*y,x*y)
            else: raise AssertionError(name)
            out.extend(rgba8(values))
    return bytes(out)


def tex_golden(name, palette=PALETTE):
    # Independent index pattern for TEX0 emitted by the guest dual VP. The
    # second form reverses lookup axes and uses different per-lane pairing.
    indices=("0022002211331133" if name=="fetch_product" else
             "0011001122332233")
    out=bytearray()
    for index in indices:
        r,g,b,a=(Fraction(c,255) for c in palette[int(index)])
        values=(r*a,g*b,b*g,a*r) if name=="fetch_product" else (b*a,r*g,a*r,g*b)
        out.extend(rgba8(values))
    return bytes(out)


def reject(fifo, code):
    try:
        bind(fifo,code)
    except Unsupported:
        return
    raise AssertionError("unexpected valid program")


def mutate(data, pos, replacement):
    return data[:pos] + replacement + data[pos+len(replacement):]


def run(root, args):
    make(root)
    image=root/"arithmetic.bin"
    code=image.read_bytes()
    assert code[256:288]==raw("contrast")
    assert code[1024:1056]==raw("tex2_mul")
    tex_image=root/"texture-arithmetic.bin"
    tex_code=tex_image.read_bytes()
    results=[]
    cases=( ("square", "square", "vp.bin", image),
            ("square", "alt_square", "vp-alt.bin", image),
            ("product", "product", "vp.bin", image),
            ("tex_product", "tex_product", "vp.bin", image),
            ("tex2_mul", "tex2_mul", "vp.bin", image),
            ("fetch_product", "fetch_product", "vp.bin", tex_image),
            ("fetch_yx_product", "fetch_yx_product", "vp.bin", tex_image) )
    for binding, name, vertex, memory in cases:
        fifo=root/(binding+".bind")
        p=bind(fifo.read_bytes(),memory.read_bytes())
        is_texture=name.startswith("fetch")
        assert isinstance(p,TextureProgram if is_texture else MultiplyProgram)
        expected=tex_golden(name) if is_texture else input_golden(name)
        values=[]
        for j in (1,3,5,7):
            for i in (1,3,5,7):
                x,y=i/8,j/8
                if p.source=="tex0" or name=="alt_square": x,y=y,x
                values.extend(p.evaluate((x,y,0,1)))
        assert bytes(int(c*255+0.5) for c in values)==expected,name
        if args:
            worker,cc,val=args[:3]
            rgba,_,diag=execute(root/vertex,fifo,memory,worker=worker,compiler=cc,
                               validator=val,cpu=len(args)==4)
            assert rgba==expected,name
            print(f"{name}: exact Vulkan/CPU/rational golden 16/16, {diag.strip()}")
        results.append(expected)
    assert len(set(results))==len(results)

    fifo=(root/"square.bind").read_bytes()
    # Each source can independently and arbitrarily select any R0 lane.
    sample=(1/8,3/8,5/8,7/8)
    lanes=tuple(product(range(4),repeat=4))
    independent_products=tuple(tuple(a*b for b in sample) for a in sample)
    for lhs,rhs in product(lanes,repeat=2):
        p=bind(fifo,mutate(code,272,mul(lhs,rhs)))
        assert p.lhs==lhs and p.rhs==rhs and p.evaluate(sample)==tuple(independent_products[a][b] for a,b in zip(lhs,rhs))
        left="".join("xyzw"[i] for i in lhs)
        right="".join("xyzw"[i] for i in rhs)
        assert f"target=r0.{left}*r0.{right};" in p.glsl()
    # Identical shader, altered guest image byte; no host shaders changed.
    tcmd=(root/"fetch_product.bind").read_bytes()
    changed=mutate(tex_code,5,b"\x3f")
    altered=root/"changed-tex.bin";altered.write_bytes(changed)
    palette=((63,20,239,49),)+PALETTE[1:]
    p=bind(tcmd,changed)
    expected=tex_golden("fetch_product",palette)
    got=bytes(int(c*255+0.5) for j in (1,3,5,7) for i in (1,3,5,7) for c in p.evaluate((j/8,i/8,0,1)))
    assert got==expected and got!=tex_golden("fetch_product")
    if args:
        worker,cc,val=args[:3]
        rgba,_,diag=execute(root/"vp.bin",root/"fetch_product.bind",altered,worker=worker,
                           compiler=cc,validator=val,cpu=len(args)==4)
        assert rgba==expected
        print(f"changed guest image: exact Vulkan/CPU/rational golden 16/16, {diag.strip()}")

    # Exhaust every non-swizzle bit of both operands and instruction fields,
    # including END, uninitialized registers, selectors, negate, precision,
    # scale, saturation, masks and write destination. Reject both routes.
    checked=0
    for pos in range(16):
        for bit in (1<<j for j in range(8)):
            # normalized bits 9..16 of word1 and word2 are encoded at
            # byte 4/8 bits 1..7 and byte 7/11 bit 0.
            if (pos,bit)==(2,1) or (pos in (4,8) and bit!=1) or (pos in (7,11) and bit==1):
                continue
            reject(fifo,mutate(code,272+pos,bytes([code[272+pos]^bit])))
            reject(tcmd,mutate(tex_code,528+pos,bytes([tex_code[528+pos]^bit])))
            checked+=2
    for limit in range(272,288): reject(fifo,code[:limit])
    for limit in range(528,544): reject(tcmd,tex_code[:limit])
    p=bind(fifo,code)
    for bad in (float("nan"),float("inf"),-float("inf"),1e300,1e30):
        try: p.evaluate((bad,0,0,1))
        except Unsupported: pass
        else: raise AssertionError("non-finite or overflowing MUL accepted")
    # R0 must be defined by the preceding MOV or TEX; bare MUL is rejected.
    reject(fifo,mutate(code,256,raw("contrast")[16:]))
    reject(tcmd,mutate(tex_code,512,raw("contrast")[16:]))
    # Real compiler partial TEX0 MOV only defines R0.xy. Neither source
    # may read .zw, even if the undefined lane is used only in one output.
    partial=(root/"tex2_mul.bind").read_bytes()
    p=bind(partial,code)
    assert p.defined_mask==3 and "vec4 r0;r0.xy=tex0.xy;" in p.glsl()
    for mask in range(16):
        # Word 0 mask bits 9..12 map to low 16-bit halfword of stored word0.
        changed_mask=mutate(code,1024,bytes([(code[1024]&~0x1e)|(mask<<1)]))
        if mask == 3:
            assert bind(partial,changed_mask).defined_mask==mask
        else:
            # Missing x/y reads or changed 2D coordinate-control metadata.
            reject(partial,changed_mask)
    for invalid in ((2,1,0,1),(3,1,0,1)):
        reject(partial,mutate(code,1040,mul(invalid,(1,0,1,0))))
        reject(partial,mutate(code,1040,mul((0,1,0,1),invalid)))
    # Incorrect coordinate control and absent binding must be rejected.
    reject((root/"tex_product.bind").read_bytes()[:12]+words(0)+words(0x00041d60,0x02000440),code)
    reject(tcmd[60:],tex_code)
    print(f"FP MUL: 128/128 CPU pixels vs rational golden, 65,536 swizzle pairs, {checked} invalid single-bit mutations rejected, bounds pass")


if __name__=="__main__":
    if len(sys.argv) not in (1,4,5) or len(sys.argv)==5 and sys.argv[4]!="--require-cpu":
        raise SystemExit("test_mul.py [worker compiler validator [--require-cpu]]")
    with tempfile.TemporaryDirectory() as td:
        run(Path(td),sys.argv[1:])
