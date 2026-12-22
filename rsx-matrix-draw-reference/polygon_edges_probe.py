"""Actual polygon perimeter and polygon stipple scopes."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from PIL import Image
from point_probe import call, build, bind, words
from triangle_probe import oracle
from polygon_probe import fan

def geometry(blob,start,w,h,reference):
    p=[];c=[]
    for i in range(start,start+6):
        v=blob[16*i:16*(i+1)]
        x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
        p.append((w/2*(x+1),h/2*(1-y)));c.append(tuple(v[12:15] if reference else v[12:]))
    return np.array(p),np.array(c)

def perimeter(blob,a,w,h,reference=False):
    p,c=geometry(blob,96,w,h,reference)
    x,y=np.meshgrid(np.arange(w)+.5,np.arange(h)+.5)
    roi=(x>=p[:,0].min()-2)&(x<=p[:,0].max()+2)&(y>=p[:,1].min()-2)&(y<=p[:,1].max()+2)
    clear=np.all(a==64,axis=-1);colored=~clear
    if reference:
        # Distinct resolution/rasterization. Only corroborate perimeter
        # location and color, not exact one-pixel raster rule.
        closest=np.full(x.shape,1e9);best=np.zeros(a.shape,float)
        for i in range(6):
            j=(i+1)%6;u=p[j]-p[i];length=np.linalg.norm(u)
            dx=x-p[i,0];dy=y-p[i,1];along=(dx*u[0]+dy*u[1])/length
            perpendicular=np.abs(dx*u[1]-dy*u[0])/length
            dd=np.sqrt(perpendicular**2+np.maximum(0,np.maximum(-along,along-length))**2)
            pick=dd<closest;closest[pick]=dd[pick]
            best[pick]=(c[i]+np.clip(along/length,0,1)[:,:,None]*(c[j]-c[i]))[pick]
        visible=colored&roi;delta=np.abs(best-a)[visible]
        assert visible.sum()>300 and closest[visible].max()<.52 and delta.max()<2.2
        print(f'public expected perimeter {visible.sum()} colored px all within .52px boundary and 2.2 color bytes; max distance {closest[visible].max():.6f}, max color delta {delta.max():.6f}')
        return
    allowed=np.zeros((h,w),bool);remaining=np.ones_like(allowed);edge=np.zeros_like(allowed)
    strict=np.zeros_like(allowed);interior=np.zeros_like(allowed)
    for i in range(6):
        j=(i+1)%6;u=p[j]-p[i];length=np.linalg.norm(u)
        dx=x-p[i,0];dy=y-p[i,1];along=(dx*u[0]+dy*u[1])/length
        perpendicular=np.abs(dx*u[1]-dy*u[0])/length
        dist=np.minimum(np.minimum(along,length-along),.5-perpendicular)
        possible=dist>=-.02;certain=dist>.02
        edge|=remaining&possible&~certain
        real=c[i]+(along/length)[:,:,None]*(c[j]-c[i])
        lo=np.maximum(0,np.floor(real-.05));hi=np.minimum(255,np.ceil(real+.05))
        constant=c[i]==c[j];lo[:,:,constant]=c[i,constant];hi[:,:,constant]=c[i,constant]
        match=np.all((a>=lo)&(a<=hi),axis=-1);exact=np.all(a==np.clip(np.floor(real+.5),0,255),axis=-1)
        allowed|=remaining&possible&match
        new_inside=remaining&certain&~edge;interior|=new_inside;strict|=new_inside&exact
        remaining&=~certain
        # Horizontal edges straddle two rows at these integer y coordinates.
        # Away from the joints every integer-x column must contain one
        # sample, independently of top/bottom row boundary tie-break.
        if abs(u[1])<.001:
            start,end=sorted([p[i,0],p[j,0]])
            yy=int(round(p[i,1]))
            for xx in range(round(start)+2,round(end)-2):
                assert np.count_nonzero(colored[yy-1:yy+1,xx])==1
    allowed|=remaining&clear;exterior=remaining&~edge
    assert np.all(allowed),('wrong perimeter pixels',np.count_nonzero(~allowed),np.argwhere(~allowed)[:10])
    assert np.all(clear[exterior]) and exterior.sum()>920000 and interior.sum()>200
    print(f'polygon perimeter certain interiors {interior.sum()} strict-nearest {strict.sum()}, exact exterior {exterior.sum()}, edge-band {edge.sum()}, colored {colored.sum()}, all {allowed.sum()}/{allowed.size} validated; horizontal columns exact')

def stipple_mask(w,h,pattern,byte_swap=True):
    x,y=np.meshgrid(np.arange(w,dtype=np.uint32),np.arange(h,dtype=np.uint32))
    shift=(x&31)^ (24 if byte_swap else 0)
    return ((np.array(pattern,dtype=np.uint32)[y&31]>>shift)&1).astype(bool)

def stipple_reference(blob,a,pattern):
    h,w=a.shape[:2];p,c=geometry(blob,102,w,h,True)
    x,y=np.meshgrid(np.arange(w)+.5,np.arange(h)+.5)
    roi=(x>=p[:,0].min()-2)&(x<=p[:,0].max()+2)&(y>=p[:,1].min()-2)&(y<=p[:,1].max()+2)
    inside=np.zeros(x.shape,bool);edge=np.zeros(x.shape,bool);real=np.full(a.shape,64.,dtype=float)
    for tri in fan(0):
        v=p[list(tri)];col=c[list(tri)]
        inv=np.linalg.inv(np.array([v[:,0],v[:,1],np.ones(3)]))
        bary=np.stack([inv[j,0]*x+inv[j,1]*y+inv[j,2] for j in range(3)],axis=-1)
        dist=bary/np.linalg.norm(inv[:,:2],axis=1)
        hit=np.all(dist>=0,axis=-1)&~inside
        edge|=np.all(dist>=-2,axis=-1)&~np.all(dist>2,axis=-1)
        real[hit]=(bary@col)[hit];inside|=hit
    region=roi&~edge;colored=np.any(a!=64,axis=-1)
    for swapped in (True,False):
        expected=inside&stipple_mask(w,h,pattern,swapped)
        delta=np.abs(np.where(expected[:,:,None],real,64)-a)
        match=np.count_nonzero((expected==colored)&region)
        colors=np.count_nonzero(np.all(delta<=2,axis=-1)&region)
        print(f'public expected stipple swapped={swapped} occupancy {match}/{region.sum()}, RGB within two {colors}/{region.sum()}, lit {np.count_nonzero(expected&region)}, MAE={delta[region].mean():.6f}')
        if swapped:assert match==colors==region.sum() and np.count_nonzero(expected&region)>200
        else:assert match<region.sum()-100

def main():
    if len(sys.argv)!=8:raise SystemExit('polygon_edges_probe.py WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES EXPECTED_PNG')
    worker,cc,val=map(Path,sys.argv[1:4]);fifo,fp,verts,png=map(Path,sys.argv[4:8])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    assert hashlib.sha256(png.read_bytes()).hexdigest()=='95589b70b1030682a1c47f40433d0a0e4cd9d49517e59819e1e576457e5be99d'
    expected=np.array(Image.open(png));assert expected.shape==(480,720,4) and np.all(expected[:,:,3]==255)
    expected=expected[:,:,:3]
    assert struct.unpack_from('>I',fs[0],0x498)[0]==0x00801480
    pattern=struct.unpack_from('>32I',fs[0],0x49c)
    assert pattern==tuple(1<<row for row in range(32))
    perimeter(fs[2],expected,720,480,True);stipple_reference(fs[2],expected,pattern)
    p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
    assert p.source=='col0' and p.lanes==(0,1,2,3)
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        for scope in (12,13):
            args=[worker,'scope',str(scope)]
            src,_=call(args+['vertex',fifo,fp,verts]);vs=build(src.decode('ascii'),'vert',root,cc,val)
            fragment=p.glsl()
            if scope==13:
                raw,_=call(args+['stipple',fifo,fp,verts])
                decoded=tuple(map(int,raw.split()))
                assert decoded==pattern
                mask_source='const uint rows[32]=uint[32]('+','.join(str(v)+'u' for v in decoded)+');\n'
                marker='void main(){'
                assert fragment.count(marker)==1
                fragment=fragment.replace(marker,mask_source+marker+'if(((rows[uint(gl_FragCoord.y)&31u]>>((uint(gl_FragCoord.x)&31u)^24u))&1u)==0u) discard;')
            f=build(fragment,'frag',root,cc,val)
            out=root/'probe.rgba'
            _,diag=call(args+['render',fifo,fp,verts,vs,f,out]);image=out.read_bytes()
            assert len(image)==1280*720*4
            print(diag.strip(),flush=True)
            a=np.frombuffer(image,dtype=np.uint8).reshape((720,1280,4))
            if scope==12:
                perimeter(fs[2],a,1280,720)
                print('polygon perimeter raw sha256',hashlib.sha256(image).hexdigest())
                wrong=a.copy();wrong[0,0,:]=0
                try:perimeter(fs[2],wrong,1280,720)
                except AssertionError:print('negative exterior mutation rejected')
                else:raise AssertionError('bad perimeter escaped oracle')
            else:
                oracle(fs[2],scope,image,fan(0),(102,6),stipple_mask(1280,720,pattern))
                try:oracle(fs[2],scope,image,fan(0),(102,6),stipple_mask(1280,720,pattern,False))
                except AssertionError:print('negative unswapped stipple rejected')
                else:raise AssertionError('unswapped stipple escaped oracle')
    print('Independent published polygon perimeter and stipple scopes only; no guest GET/flip')
if __name__=='__main__':main()
