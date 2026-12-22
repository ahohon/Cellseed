"""One actual published POINTS scope through standalone Vulkan, not GCM/flip."""
from pathlib import Path
import hashlib,sys,tempfile,struct,math
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'fp-mov-reference'))
from replay import call,build
from fp import bind
from fixtures import words


def main():
    if len(sys.argv) not in (7,8):raise SystemExit('point_probe.py WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES [OUTPUT_RGBA]')
    worker,cc,val=map(Path,sys.argv[1:4]);fifo,fp,verts=map(Path,sys.argv[4:7])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h,'wrong immutable published capture'
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        src,_=call([worker,'vertex',fifo,fp,verts]);src=src.decode('ascii')
        # Same actual captured FP bytes decoded independently by FP reference.
        p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
        assert p.source=='col0' and p.lanes==(0,1,2,3)
        vs=build(src,'vert',root,cc,val);f=build(p.glsl(),'frag',root,cc,val)
        out=root/'probe.rgba';_,diag=call([worker,'render',fifo,fp,verts,vs,f,out]);image=out.read_bytes();assert len(image)==1280*720*4
        # Independent first point oracle, using the public draw spec and
        # captured four vertex records; z=-1 and w=1. Near-boundary sample
        # centers have no asserted exact coverage due fixed-point raster setup.
        # Every interior point and exterior clear pixel must match exactly;
        # boundary pixels can only be clear or the corresponding point color.
        point=[]
        for i in range(4):
            v=fs[2][i*16:(i+1)*16];x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
            point.append((640*(x+1),360*(1-y),v[12:]))
        clear=bytes([64])*4
        counts=[0]*4;certain=[0]*4;outside=0;boundary=0
        for y in range(720):
            for x in range(1280):
                actual=image[4*(1280*y+x):4*(1280*y+x+1)]
                matches=[(i,max(abs(x+.5-px),abs(y+.5-py)),c) for i,(px,py,c) in enumerate(point) if max(abs(x+.5-px),abs(y+.5-py))<=2.51]
                if not matches:
                    assert actual==clear,('unexpected exterior pixel',x,y,actual);outside+=1;continue
                assert len(matches)==1,'overlapping point probes unsupported'
                i,radius,c=matches[0]
                if radius<2.49:
                    assert actual==c,('wrong certain point color/coverage',i,x,y,actual,c);certain[i]+=1
                else:
                    assert actual in (c,clear),('wrong boundary point color',i,x,y,actual,c);boundary+=1
                counts[i]+=actual==c
        assert all(n>=16 for n in certain) and all(16<=n<=36 for n in counts)
        print(diag.strip());print('first-point centers:',[(round(x,4),round(y,4),c.hex()) for x,y,c in point]);print('exact interior point pixels',certain,'actual colored pixels',counts,'exact exterior clear',outside,'edge-band pixels',boundary)
        print('Standalone actual published POINTS draw only; no GCM consumption/display flip. Clear-depth and depth-write diagnostic reset assumptions.')
        if len(sys.argv)==8:
            with Path(sys.argv[7]).open('xb') as f:f.write(image)

if __name__=='__main__':main()
