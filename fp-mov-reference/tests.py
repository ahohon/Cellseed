import itertools,struct,sys,tempfile
from pathlib import Path
from fp import bind,decode,Unsupported
from fixtures import NAMES,make,raw

def fail(fn):
    try:fn()
    except Unsupported:return
    raise AssertionError("invalid program accepted")
def main():
    # Bits 9..16 of normalized operand 0 correspond to the first two stored bytes of word1.
    r=raw("identity");assert decode(r).lanes==(0,1,2,3)
    for sw in itertools.product(range(4),repeat=4):
        code=bytearray(r)
        x=int.from_bytes(code[4:6],"big") + (int.from_bytes(code[6:8],"big")<<16)
        x=(x&~(255<<9)) | sum(v<<(9+2*i) for i,v in enumerate(sw))
        code[4:8]=struct.pack(">2H",x&65535,x>>16)
        p=decode(code);sentinel=(0x80000000,0x7fc00000,0xdeadbeef,77)
        assert p.lanes==sw and p.evaluate(sentinel)==tuple(sentinel[i] for i in sw)
    # Every singleton bit mutation of the real COLOR0 opcode outside its swizzle must fail,
    # including half-register destination, LAST, input register, negate, predicate, saturate, endian.
    for bit in range(128):
        b=bytearray(r);b[bit//8]^=1<<(bit%8)
        if bit//8 in (4,6,7,5):
            lane_mask=bytes.fromhex("fe000001")
            if lane_mask[bit//8-4] & (1<<(bit%8)):continue
        fail(lambda:decode(b))
    for b in (b"",r[1:],r+b"!",r+r,r[::-1],raw("contrast"),raw("contrast")[:16],raw("contrast")[16:]):
        fail(lambda b=b:decode(b))
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);make(d);local=(d/"local.bin").read_bytes()
        for name in NAMES:
            cmd=(d/(name+".bind")).read_bytes();assert bind(cmd,local)==decode(raw(name))
        cmd=(d/"identity.bind").read_bytes();t=(d/"tex_xyxy.bind").read_bytes()
        for cmd2,mem in [(cmd[4:],local),(cmd+b"\0"*4,local),(cmd,local[:271]),(cmd,local+b"x"*4096),
                         (t[:8]+t[16:],local),(t[:15]+b"\x00"+t[16:],local),
                         (cmd[:8]+t[8:16]+cmd[8:],local),(cmd[:8]+cmd[12:]+cmd[8:12],local)]:
            fail(lambda:bind(cmd2,mem))
        for at in (0,1,2,3,7,8,9,10,11,12,13,14,15):
            b=bytearray(cmd);b[at]^=0x40;fail(lambda:bind(b,local))
        for addr in (0,2,3,0x102,0x103,0x111,0xfffffd01,0x1fffff01,0x701):
            fail(lambda:bind(cmd[:4]+struct.pack(">I",addr)+cmd[8:],local))
    print("FP MOV CPU: 256 swizzles, canonical-bit rejections, single-op decoder rejects multi-op MUL, address/control/length bounds pass")
if __name__=="__main__":main()
