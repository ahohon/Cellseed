"""Audit captured unchanged open PSL1GHT sample data against its pinned build."""
import hashlib, pathlib, re, sys, struct
r,w=map(pathlib.Path,sys.argv[1:])
def sha(b): return hashlib.sha256(b).hexdigest()
for name,filename,size in [('font-vp-queued.bin','vpshader_dbgfont.vpo',48),('font-fragment-guest.bin','fpshader_dbgfont.fpo',80)]:
    b=(r/'samples/graphics/rsxtest/build'/filename).read_bytes()
    a=(w/name).read_bytes()
    assert b[:4]==b'RSXS' and struct.unpack_from('>II',b,12)==(64,size)
    assert a==b[64:64+size]
    print(filename,len(b),sha(b),'exact captured microcode bytes',size,sha(a))
p=r/'samples/graphics/debugfont_renderer/source/debugfontdata.h'
b=bytes(int(v,16) for v in re.findall(r'0x[0-9a-fA-F]{2}',p.read_text()))
assert len(b)==16384 and b==(w/'font-texture-guest.bin').read_bytes() and set(b)=={0,255}
print('atlas',len(b),sha(b),'matches source',sha(p.read_bytes()),'binary texels')
for field in ('fragment','texture','position','uv','color'):
    a=(w/f'font-{field}-guest.bin').read_bytes()
    g=(w/f'font-{field}-with-guards.bin').read_bytes()
    assert g[16:-16]==a
    print(field,'guarded exact',len(g),sha(g))
