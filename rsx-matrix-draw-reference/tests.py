"""Independent authored-stream regressions and optional actual unpublished capture.
No capture is treated as a published draw; only CPU shader/attribute inspection.
"""
from pathlib import Path
from struct import pack,unpack
import hashlib,sys,tempfile,subprocess,re

HERE=Path(__file__).resolve().parent
P=HERE.parent/'vp-mov-reference'
F=HERE.parent/'fp-mov-reference'


def words(*v):return pack('>'+len(v)*'I',*v)
def packet(m,*v,fixed=False):return words((0x40000000 if fixed else 0)|(len(v)<<18)|m,*v)
def b32(v):return unpack('>I',pack('>f',v))[0]


def invoke(worker,fifo,fp,verts,fpbase=0x2000,vbase=0x4000,published=False):
    p=subprocess.run([worker,'--published' if published else '--unpublished',str(fifo),hex(fpbase),str(fp),hex(vbase),str(verts)],capture_output=True,text=True,timeout=20)
    return p


def parsed(stdout):
    vertex=[];batches=[];draws=[]
    for line in stdout.splitlines():
        if line.startswith('draw='):
            d={k:int(v,0) for k,v in (s.split('=') for s in line.split())};draws.append(d)
        elif line.startswith(' batch '):batches.append(tuple(map(int,line.split()[1:])))
        elif line.startswith(' vertex '):
            v=line.split();assert len(v)==22 and v[2]=='input' and v[7]=='color_in' and v[12]=='clip' and v[17]=='col',v
            vertex.append((int(v[1]),tuple(int(x,16) for x in v[3:7]),tuple(int(x,16) for x in v[8:12]),tuple(int(x,16) for x in v[13:17]),tuple(int(x,16) for x in v[18:22])))
    return draws,batches,vertex


def authored(root,worker):
    # This stream is author-generated from the public PSL1GHT method layout,
    # not copied from the original primitives command capture. It deliberately
    # uses distinct offsets, padded nonidentical strides, matrix translations,
    # a non-incrementing batch packet and a later matrix update.
    raw=bytes.fromhex((P/'matrix.hex').read_text());fps=bytes.fromhex((F/'identity.hex').read_text())
    fp=root/'fp.bin';fp.write_bytes(fps)
    fifo=root/'fifo.bin';verts=root/'verts.bin'
    data=bytearray([0xcd])*256
    points=[(-.5,-.25,-1),(.25,.5,-1),(.75,-.5,-1),(-.25,.25,-1)]
    colors=[(17,39,201,255),(255,7,0,151),(128,255,1,0),(255,0,255,255)]
    for i,(p,c) in enumerate(zip(points,colors)):
        data[i*24:i*24+12]=pack('>3f',*p)
        data[128+i*8:132+i*8]=bytes(c)
    verts.write_bytes(data)
    def matrix(first,shift):
        return packet(0x1efc,first,*(b32(v) for v in (1,0,0,shift,0,1,0,0,0,0,1,0,0,0,0,1)))
    pre=packet(0x0324,0x01010101)+packet(0x1e9c,0,0)+packet(0xb80,*unpack('>20I',raw))+packet(0x1ff0,9)+packet(0x1ef8,0x20ffff)
    pre+=matrix(0,.5)+packet(0x1740,0x1832)+packet(0x1680,0x4000)+packet(0x174c,0x0844)+packet(0x168c,0x4080)+packet(0x08e4,0x2001)+packet(0x1ff4,0x21)+packet(0x1d60,0x02000440)
    first=packet(0x1ee0,b32(5))+packet(0x1714,0,0,0,fixed=True)+packet(0x1808,1)+packet(0x1814,0x01000001,0x00000000,fixed=True)+packet(0x1808,0)
    second=matrix(0,0)+packet(0x1808,2)+packet(0x1814,0x01000002)+packet(0x1808,0)
    stream=pre+first+second;fifo.write_bytes(stream)
    p=invoke(worker,fifo,fp,verts);assert p.returncode==0 and not p.stderr,p
    ds,bs,vs=parsed(p.stdout)
    assert [d['primitive'] for d in ds]==[1,2] and [d['vertices'] for d in ds]==[3,2]
    assert bs==[(1,2),(0,1),(2,2)]
    assert [d['p_stride'] for d in ds]==[24,24] and [d['c_stride'] for d in ds]==[8,8]
    assert 'complete_render=0' in p.stdout and 'UNPUBLISHED' in p.stdout
    expected=[]
    for i,shift in ((1,.5),(2,.5),(0,.5),(2,0),(3,0)):
        pos=tuple(b32(v) for v in (*points[i],1))
        color=tuple(b32(c/255) for c in colors[i]);clip=tuple(b32(v) for v in (points[i][0]+shift,*points[i][1:],1))
        expected.append((i,pos,color,clip,color))
    assert vs==expected,(vs,expected)
    # Change only a captured guest color byte; shader/constant code unchanged.
    changed=bytearray(data);changed[128+8+2]=128;verts.write_bytes(changed)
    p=invoke(worker,fifo,fp,verts);assert p.returncode==0;_,_,v2=parsed(p.stdout)
    assert v2[0][2][2]==b32(128/255) and v2[0][4][2]==b32(128/255) and v2[1:]==vs[1:]
    verts.write_bytes(data)
    checked=0
    def reject(s,why='',fpbytes=None,mem=None,fb=0x2000,vb=0x4000):
        nonlocal checked
        assert isinstance(s,bytes)
        fifo.write_bytes(s);fp.write_bytes(fps if fpbytes is None else fpbytes);verts.write_bytes(data if mem is None else mem)
        q=invoke(worker,fifo,fp,verts,fb,vb)
        assert q.returncode==1 and not q.stdout and (not why or why in q.stderr),(why,q)
        checked+=1
    reject(packet(0x0120,0)+stream,'unrecognized method')
    reject(stream+packet(0x0120,0),'unrecognized method') # no published partial draws
    reject(stream[:-4],'incomplete contiguous packet')
    reject(pre+packet(0x1808,1)+packet(0x1814,0),'incomplete')
    reject(pre+packet(0x1808,11),'topology')
    reject(pre+packet(0x1808,1)+packet(0x0324,0)+packet(0x1808,0),'inside draw')
    reject(pre+packet(0x1814,0),'outside active draw')
    reject(pre+packet(0x1808,1)+packet(0x1814,0x01ffffff)+packet(0x1808,0),'vertex range')
    reject(pre+packet(0x1808,1)+packet(0x1814,0x00000100)+packet(0x1808,0),'local read outside')
    reject(pre.replace(packet(0x1740,0x1832),packet(0x1740,0x1831))+first,'F32x3')
    reject(pre.replace(packet(0x174c,0x0844),packet(0x174c,0x0847))+first,'UBx4')
    reject(pre.replace(packet(0x1680,0x4000),packet(0x1680,0x80004000))+first,'local attribute')
    reject(pre.replace(packet(0x168c,0x4080),packet(0x168c,0x4ff0))+first,'local read outside')
    reject(pre.replace(packet(0x1ff0,9),packet(0x1ff0,3))+first,'ATTR0/3 mask')
    reject(pre.replace(packet(0x1ff4,0x21),packet(0x1ff4,0x4000))+first,'result masks')
    reject(pre.replace(packet(0x1ef8,0x20ffff),packet(0x1ef8,0x30ffff))+first,'timeout')
    reject(pre.replace(packet(0x1d60,0x02000440),packet(0x1d60,0))+first,'FP control')
    reject(pre.replace(packet(0x08e4,0x2001),packet(0x08e4,0x2002))+first,'local aligned FP')
    reject(stream,'FP outside',fpbytes=bytes(16))
    reject(stream,'local read outside',fpbytes=fps[:-1])
    reject(stream,'overlapping local windows',vb=0x2000)
    reject(pre.replace(matrix(0,.5),matrix(465,.5))+first,'exceeds bank')
    reject(pre.replace(matrix(0,.5),matrix(4,.5))+first,'outside bound')
    reject(pre.replace(matrix(0,.5),packet(0x1efc,0,0,0,0,0))+first,'incomplete matrix')
    flip=words(0x0004feac,0)
    reject(flip+stream,'flip token')
    reject(stream+flip+packet(0x0100,0),'flip token')
    reject(stream+words(0x0004feac,8),'display buffer')
    fifo.write_bytes(stream+flip);q=invoke(worker,fifo,fp,verts,published=True)
    assert q.returncode==0 and 'pending_flip=0' in q.stdout and 'complete_render=0' in q.stdout
    print(f'Authored method stream: 2 draws, 5 guest vertices and repeated/changed state exact; {checked} invalid captures rejected without partial output')


def actual(worker,fifo,fp,verts,published=False):
    files=(fifo,fp,verts);expected_hash=(('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775' if published else '1454a5ce1266a86d9db3b9ccf968082fb9307a6e6500f107c18f126bb4815f77'),'332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')
    for p,n,h in zip(files,(1364 if published else 1356,16,1728),expected_hash):
        d=p.read_bytes();assert len(d)==n and hashlib.sha256(d).hexdigest()==h,f'wrong pinned observer capture {p.name}'
    output=invoke(worker,fifo,fp,verts,0xa8c000,0xa8c400,published);assert output.returncode==0 and not output.stderr,output
    ds,bs,vs=parsed(output.stdout)
    # Independent ranges from the public primitives README, not parsed FIFO
    # values or derived from the implementation under test. Some triangles
    # contain an incomplete tail; preserve all guest batch references here.
    ranges=((1,0,4),(2,4,4),(4,8,4),(3,12,4),(5,16,8),(6,24,8),(7,32,8),(9,40,8),(8,48,8),(10,78,6),(10,84,6),(10,90,6),(10,96,6),(10,102,6))
    assert [d['primitive'] for d in ds]==[t for t,_,_ in ranges]
    assert [d['vertices'] for d in ds]==[n for _,_,n in ranges]
    assert bs==[(s,n) for _,s,n in ranges]
    assert len(vs)==86 and all((d['input_mask'],d['result_mask'],d['constants'],d['p_offset'],d['p_stride'],d['c_offset'],d['c_stride'],d['fp'])==(9,0x25,256,0xa8c400,16,0xa8c40c,16,0xa8c000) for d in ds)
    # Independently pin actual matrix coefficients; for these positions
    # z=-1, matrix clip.x/y unchanged, clip.z=-1, clip.w=1 exactly.
    raw=fifo.read_bytes()
    assert unpack('>18I',raw[0xf8:0x140])==(0x441efc,0x100,0x3f800000,0,0,0,0,0x3f800000,0x80000000,0,0,0,0xbf80068e,0xc0000347,0,0,0xbf800000,0)
    data=verts.read_bytes();want=[]
    for _,s,n in ranges:
        for i in range(s,s+n):
            p=data[i*16:(i+1)*16];pos=unpack('>3I',p[:12])+(0x3f800000,)
            assert pos[2]==0xbf800000
            color=tuple(b32(x/255) for x in p[12:]);want.append((i,pos,color,pos,color))
    assert vs==want,'actual captured vertex input or exact clip/color differs'
    expected_packets=110 if published else 109
    assert f'packets={expected_packets} draws=14 deferred_writes=97' in output.stdout and 'complete_render=0' in output.stdout
    if published:
        assert raw[-8:]==words(0x0004feac,0) and 'pending_flip=0' in output.stdout
    print(f'Original {"PUBLISHED but unconsumed" if published else "UNPUBLISHED"} guest capture: hash-checked {expected_packets} packets, 14 scope ranges, 86/86 exact input/clip/color vertex references, 97 deferred effects; no rendering or flip completion')

if __name__=='__main__':
    if len(sys.argv) not in (2,6) or len(sys.argv)==6 and sys.argv[2] not in ('--actual','--published'):raise SystemExit('tests.py inspect [--actual|--published FIFO FP VERTICES]')
    with tempfile.TemporaryDirectory() as td:authored(Path(td),sys.argv[1])
    if len(sys.argv)==6:actual(sys.argv[1],*map(Path,sys.argv[3:]),published=sys.argv[2]=='--published')
