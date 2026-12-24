"""Measure explicit reference-model disagreement, not hardware error."""
from pathlib import Path
import struct
s=Path('separate-shaded.rgb.bin').read_bytes();f=Path('fused-shaded.rgb.bin').read_bytes()
d1=Path('separate.depth.bin').read_bytes();d2=Path('fused.depth.bin').read_bytes()
v1=Path('separate-shaded.rgba-words.bin').read_bytes();v2=Path('fused-shaded.rgba-words.bin').read_bytes()
assert len(v1)==len(v2) and len(s)==len(f)
n=len(v1)//25;words=0;frags=0
for k in range(n):
 a=struct.unpack_from('>IIB4I',v1,k*25);b=struct.unpack_from('>IIB4I',v2,k*25);assert a[:3]==b[:3]
 c=sum(x!=y for x,y in zip(a[3:],b[3:]));words+=c;frags+=bool(c)
r=[sum(x!=y for x,y in zip(s[i:i+3],f[i:i+3])) for i in range(0,len(s),3)]
print('owner identical',Path('separate.owner.bin').read_bytes()==Path('fused.owner.bin').read_bytes())
print('depth words differing',sum(d1[i:i+4]!=d2[i:i+4] for i in range(0,len(d1),4)))
print('RGBA model difference',frags,'winner records',words,'words')
print('quantized RGB difference',sum(bool(x) for x in r),'pixels',sum(r),'channels')
print('nonzero RGB pixels separate',sum(any(s[i:i+3]) for i in range(0,len(s),3)))
