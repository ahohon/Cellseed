"""Read-only final packet/state audit; no emulation or guest writes."""
import hashlib, struct, pathlib, sys
from fractions import Fraction
first,second=map(pathlib.Path,sys.argv[1:])
def check_input(path, expected, length):
    b=path.read_bytes()
    assert hashlib.sha256(b).hexdigest()==expected and len(b)==length
    return struct.unpack('>'+str(len(b)//4)+'I',b)
def packets(words, base):
    i=0
    while i<len(words):
        h=words[i]; n=(h>>18)&0x7ff
        assert h & ~0x5ffcffff == 0 and n and i+1+n<=len(words) and h&3==0
        m=h&0xffff
        v=words[i+1:i+1+n]
        yield base+4*i,m,v,bool(h&0x40000000)
        i+=n+1
    assert i==len(words)
f=check_input(first,'25447f5b3a13b8682529de9b25091c0f870a8e01895e64d0fe710fa96ac553d6',48)
s=check_input(second,'af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693',3260)
p=list(packets(f,0x1000))+list(packets(s,0x1030))
print('first',len(list(packets(f,0x1000))),'packets; second',len(list(packets(s,0x1030))),'packets, words 12+815')
modes={0x183c:('cull',0),0x310:('blend',0),0x304:('alpha-test',0),0x374:('logic',0),0x348:('two-sided-stencil',0),0x328:('stencil-test',0),0x300:('dither',1),0x36c:('blend-MRT',0)}
writes={m:[] for m in modes}
for at,m,v,ni in p:
    for j,val in enumerate(v):
        reg=m if ni else m+4*j
        if reg in modes: writes[reg].append((at,val))
for m,(name,ref) in modes.items():
    print(f'{m:04x} {name:20s} reference init {ref} explicit guest writes {[(hex(a),v) for a,v in writes[m]]}')
assert all(not writes[m] for m in modes if m not in (0x310,0x374))
assert writes[0x310]==[(0x1ba0,1)] and writes[0x374]==[(0x1ba8,0)]
expected={0x1b8c:(0x314,(0x3020302,0x3030303)),0x1b98:(0x320,(0x80068006,)),0x1ba0:(0x310,(1,)),0x1ba8:(0x374,(0,)),0x1bb0:(0xa74,(0,)),0x1bf8:(0x1ff0,(0x109,)),0x1c00:(0x1ff4,(0x4021,)),0x1c08:(0x1ef8,(0x20ffff,)),0x1c10:(0x8e4,(0xee62b81,)),0x1c18:(0xb40,(1,)),0x1c20:(0x1d60,(0x02000440,)),0x1c28:(0x1a00,(0xee5eb00,0x1a129)),0x1c34:(0x1a10,(0xaaff,)),0x1c3c:(0x1a18,(0x00800080,)),0x1c44:(0x1840,(0x00100080,)),0x1c4c:(0x1a0c,(0x80060000,)),0x1c54:(0x1a14,(0x02052000,)),0x1c5c:(0x1a08,(0x10010101,)),0x1c64:(0x1740,(0xc32,)),0x1c6c:(0x1680,(0xee5ba80,)),0x1c74:(0x1760,(0x822,)),0x1c7c:(0x16a0,(0xee59a00,)),0x1c84:(0x174c,(0x1042,)),0x1c8c:(0x168c,(0xee55980,)),0x1ca4:(0x1808,(8,)),0x1cac:(0x1814,(0x0f000000,)),0x1cb4:(0x1808,(0,)),0x1cdc:(0x1d6c,(0xfe0,)),0x1ce4:(0x1d70,(0x10000,))}
actual={a:(m,v) for a,m,v,_ in p}
for a,expected_pair in expected.items(): assert actual[a]==expected_pair,(hex(a),actual[a],expected_pair)
v=actual[0x1ce4][1][0]
swap=(v&0xff00ff00)|((v>>16)&0xff)|((v&0xff)<<16)
assert actual[0x1cdc][1][0]==16*254 and swap==1
print('PASS',len(expected),'font state/scope/label packets; label slot254, decoded release1')
# Ideal only: nearest-even is a permitted adjacent-level selection, with or
# without ties. Show this over sample rationals, not a physical dither test.
n=0
for den in (1,2,3,7,16,257):
    for num in range(255*den+1):
        x=Fraction(num,den); c=-(-x.numerator//x.denominator)
        assert round(x) in (max(0,c-1),c); n+=1
print('PASS ideal RNE adjacent-level membership',n,'test rationals; hardware pattern not measured')
