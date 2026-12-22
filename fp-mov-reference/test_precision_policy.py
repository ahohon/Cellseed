"""CPU policy fixtures only: exercise acceptance/rejection, never claim GPU results."""
from itertools import product
import math
from struct import pack,unpack
from precision_policy import require_strict_rgba8,verify_texture_mul_pixel,PrecisionMismatch


def f32(x):return unpack('>f',pack('>f',x))[0]
def frombits(x):return unpack('>f',pack('>I',x))[0]


def fail(fn,needle):
    try:fn()
    except PrecisionMismatch as e:
        assert needle in str(e),(needle,str(e))
    else:raise AssertionError('unexpectedly accepted inadequate precision evidence')


def main():
    # Actual RTX strict-nearest difference reported by the separate native
    # harness: 85 03 03 85 rather than 85 04 04 85. Here model independently
    # computed binary32 operands; this CPU test is NOT a second GPU run.
    channels=(242,129,7,140);lhs=(0,1,2,3);rhs=(3,2,1,0)
    sample=tuple(f32(c/255) for c in channels)
    mul=tuple(f32(sample[a]*sample[b]) for a,b in zip(lhs,rhs))
    args=dict(expected_texel=channels,lhs=lhs,rhs=rhs,measured_sample=sample,
              measured_mul=mul,measured_unorm=(133,3,3,133),
              measured_explicit_uint=(133,4,4,133))
    result=verify_texture_mul_pixel(**args)
    assert result.expected_nearest==(133,4,4,133) and not result.strict_nearest
    assert verify_texture_mul_pixel(**(args|{'measured_unorm':(133,4,4,133)})).strict_nearest
    # A different valid lower neighbor of 132.86 (even though nearest 133)
    # demonstrates validation is not a GPU-specific exception table.
    assert not verify_texture_mul_pixel(**(args|{'measured_unorm':(132,4,4,133)})).strict_nearest
    # Nearest + 1 and nearest - 1 are NOT both permissible; do not broaden
    # the byte comparison to an absolute tolerance, especially at endpoints.
    for invalid in ((133,5,4,133),(134,4,4,133),(133,2,4,133)):
        fail(lambda:verify_texture_mul_pixel(**(args|{'measured_unorm':invalid})), 'enclosing integer')
    fail(lambda:verify_texture_mul_pixel(**(args|{'measured_explicit_uint':(133,3,3,133)})), 'rational golden')
    fail(lambda:verify_texture_mul_pixel(**(args|{'measured_sample':(sample[0],sample[2],sample[1],sample[3])})), 'texture sample')
    # Wrong arithmetic can still map to the SAME permitted two byte values.
    # This must fail the binary32 ALU verification before byte classification.
    wrong=tuple(f32(v-.00001) if i in (1,2) else v for i,v in enumerate(mul))
    fail(lambda:verify_texture_mul_pixel(**(args|{'measured_mul':wrong})), 'correctly-rounded')
    for bad in ((float('nan'),)*4,(float('inf'),)*4,(0.2,)*4,(.5,.5,.5)):
        fail(lambda:verify_texture_mul_pixel(**(args|{'measured_mul':bad})), 'binary32' if len(bad)==4 else 'incomplete')
    # Some legitimate fixed-function texture decoding uses a slightly biased
    # reciprocal multiply. These actual llvmpipe values are in the previous
    # native probe report, but beyond the strict adjacent binary32 envelope.
    sample_approx=tuple(map(frombits,(0x3f72f2f4,0x3f018182,0x3ce0e0e2,0x3f0c8c8d)))
    prod=tuple(f32(sample_approx[a]*sample_approx[b]) for a,b in zip(lhs,rhs))
    approx=verify_texture_mul_pixel(**(args|{'measured_sample':sample_approx,'measured_mul':prod}))
    assert not approx.sample_adjacent and approx.max_sample_relative_error<1e-6
    # Endpoints 0 and 1 map to exactly 0 and 255, without neighbor allowance.
    blackwhite=(0,255,255,0);base=dict(expected_texel=blackwhite,lhs=(0,1,2,3),rhs=(0,1,2,3),
         measured_sample=(0.0,1.0,1.0,0.0),measured_mul=(0.0,1.0,1.0,0.0),
         measured_unorm=blackwhite,measured_explicit_uint=blackwhite)
    assert verify_texture_mul_pixel(**base).strict_nearest
    for invalid in ((1,255,255,0),(0,254,255,0)):
        fail(lambda:verify_texture_mul_pixel(**(base|{'measured_unorm':invalid})), 'enclosing integer')
    fail(lambda:verify_texture_mul_pixel(**(base|{'measured_sample':(0.0,frombits(0x3f7fffff),1.0,0.0)})), 'texture sample')
    # Full portable sweep of 65,536 pairs + all four lanes. Exclude no input
    # bytes, and never permit the wrong side of nearest when there are two
    # neighbors; actual shader evaluation is not claimed by this CPU test.
    checked=0
    for a,b in product(range(256),repeat=2):
        px=(a,b,a,b);sample=tuple(f32(c/255) for c in px)
        val=f32(sample[0]*sample[1]);quant=(2*a*b+255)//510
        lo,hi=math.floor(val*255),math.ceil(val*255)
        # Measured binary32 may be fractionally off an exact mathematical
        # integer after UNORM decode and product. Choose each actual neighbor
        # only; explicit nearest still has to match the rational integer.
        for byte in set((lo,hi)):
            r=verify_texture_mul_pixel(expected_texel=px,lhs=(0,)*4,rhs=(1,)*4,
              measured_sample=sample,measured_mul=(val,)*4,measured_unorm=(byte,)*4,
              measured_explicit_uint=(quant,)*4)
            assert r.strict_nearest==(byte==quant)
            checked+=1
    golden=bytes((133,4,4,133))*16
    require_strict_rgba8(golden,golden)
    fail(lambda:require_strict_rgba8(golden,bytes((133,3,3,133))*16),'strict RGBA8 readback differs')
    fail(lambda:require_strict_rgba8(golden,golden[:-1]),'length')
    print(f'FP precision policy: 65,536 texel pairs, {checked} measured-neighbor models, strict mode and negative controls pass')


if __name__=='__main__':main()
