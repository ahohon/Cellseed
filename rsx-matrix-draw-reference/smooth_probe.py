"""Actual smooth LINE_LOOP probe with Mesa-specific analytical coverage test."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from PIL import Image
from point_probe import call, build, bind, words

def geometry(blob,w,h,reference=False):
    p=[];c=[]
    for i in range(12,16):
        v=blob[16*i:16*(i+1)]
        x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
        p.append((w/2*(x+1),h/2*(1-y)));c.append(tuple(v[12:15] if reference else v[12:]))
    return np.array(p),np.array(c)

def public_rgb(blob,a):
    h,w=a.shape[:2];p,c=geometry(blob,w,h,True)
    x,y=np.meshgrid(np.arange(w)+.5,np.arange(h)+.5)
    roi=(x>=p[:,0].min()-3)&(x<=p[:,0].max()+3)&(y>=p[:,1].min()-3)&(y<=p[:,1].max()+3)
    colored=np.any(a!=64,axis=-1)&roi
    match=np.zeros(x.shape,bool);distmin=np.full(x.shape,1e9);errmin=np.full(x.shape,1e9)
    for i in range(4):
        j=(i+1)%4;u=p[j]-p[i];length=np.linalg.norm(u)
        dx=x-p[i,0];dy=y-p[i,1];along=(dx*u[0]+dy*u[1])/length
        perpendicular=np.abs(dx*u[1]-dy*u[0])/length
        dist=np.sqrt(perpendicular**2+np.maximum(0,np.maximum(-along,along-length))**2)
        real=c[i]+np.clip(along/length,0,1)[:,:,None]*(c[j]-c[i])
        err=np.max(abs(real-a),axis=-1)
        match|=(dist<=.72)&(err<=1.1);distmin=np.minimum(distmin,dist);errmin=np.minimum(errmin,np.where(dist<=.72,err,1e9))
    assert colored.sum()==710 and np.all(match[colored])
    # Original reference displays two adjacent rows for both horizontal
    # smooth segments. Exclude the corners and check exact occupancy.
    for i,j in [(0,1),(2,3)]:
        x0,x1=sorted([p[i,0],p[j,0]]);yy=round(p[i,1])
        for xx in range(round(x0)+2,round(x1)-2):
            assert colored[yy-1,xx] and colored[yy,xx]
    print(f'public RGB smooth loop {colored.sum()}/{colored.sum()} within .72px and 1.1 color bytes, max distance={distmin[colored].max():.6f} max matched delta={errmin[colored].max():.6f}; both horizontal rows covered')
    # Separate scope 10 investigation: identical hexagons at +216 x
    # (different positions) in the public expected image. The smooth
    # reference has extra boundary pixels and changed RGB. A plain fan
    # cannot be justified as an exact smooth-mode implementation.
    fill=a[150:235,300:460];smooth=a[150:235,516:676]
    b=np.any(fill!=64,axis=-1);c=np.any(smooth!=64,axis=-1)
    delta=abs(fill.astype(int)-smooth)
    extra=np.count_nonzero(c&~b);lost=np.count_nonzero(b&~c);changed=np.count_nonzero(b&c&np.any(delta!=0,axis=-1))
    assert extra>0 and changed>0
    print(f'public polygon smoothing evidence: fill={b.sum()} smooth={c.sum()} extra={extra} lost={lost} shared RGB changed={changed}; scope 10 remains unsupported')

def smooth_oracle(blob,a,alpha_control=False):
    # Independent mathematical model derived from Mesa 25.0.7's
    # draw_pipe_aaline.c: width-one AA lines are expanded to half-width
    # 1.0, with .5 added to both endpoints. Endpoint attributes remain
    # unchanged. Coverage alpha = lateral and axial falloffs multiplied.
    # This is deliberately separate from the ordinary rectangular oracle.
    h,w=a.shape[:2];p,c=geometry(blob,w,h)
    x,y=np.meshgrid(np.arange(w)+.5,np.arange(h)+.5)
    clear=np.all(a==64,axis=-1);allowed=np.zeros(clear.shape,bool)
    remaining=np.ones_like(clear);edge=np.zeros_like(clear);interior=np.zeros_like(clear);strict=np.zeros_like(clear)
    for i in range(4):
        j=(i+1)%4;u=p[j]-p[i];length=np.linalg.norm(u)
        dx=x-p[i,0];dy=y-p[i,1];along=(dx*u[0]+dy*u[1])/length
        perpendicular=np.abs(dx*u[1]-dy*u[0])/length
        axial=np.minimum(along+.5,length+.5-along)
        dist=np.minimum(axial,1-perpendicular)
        possible=dist>=-.02;certain=dist>.02
        edge|=remaining&possible&~certain
        real=c[i]+((along+.5)/(length+1))[:,:,None]*(c[j]-c[i])
        if alpha_control:real[:,:,3]=255*np.clip(1-perpendicular,0,1)*np.clip(axial,0,1)
        lo=np.maximum(0,np.floor(real-.05));hi=np.minimum(255,np.ceil(real+.05))
        constant=c[i]==c[j]
        if alpha_control:constant[3]=False
        lo[:,:,constant]=hi[:,:,constant]=c[i,constant]
        match=np.all((a>=lo)&(a<=hi),axis=-1);exact=np.all(a==np.clip(np.floor(real+.5),0,255),axis=-1)
        allowed|=remaining&possible&match;new=remaining&certain&~edge;interior|=new;strict|=new&exact
        remaining&=~certain
    allowed|=remaining&clear;exterior=remaining&~edge
    assert np.all(allowed),('wrong smooth pixels',np.count_nonzero(~allowed),np.argwhere(~allowed)[:10])
    assert np.all(clear[exterior]) and exterior.sum()>920000 and interior.sum()>1000
    lit=~clear
    if not alpha_control:
        assert np.all(a[lit,3]==0)
    else:
        partial=np.count_nonzero(lit&(a[:,:,3]>0)&(a[:,:,3]<255))
        assert partial>1000,'expected fractional smoothing alpha with opaque control'
        print(f'test-only opaque-alpha control fractional coverage samples {partial}/{lit.sum()}')
    print(f'smooth loop alpha_control={alpha_control} certain interiors {interior.sum()} strict-nearest {strict.sum()}, exact exterior {exterior.sum()}, edge-band {edge.sum()}, colored {lit.sum()}, all {allowed.sum()}/{allowed.size} validated, sha256 {hashlib.sha256(a.tobytes()).hexdigest()}')

def main():
    if len(sys.argv) not in (8,9):raise SystemExit('smooth_probe.py WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES EXPECTED_PNG [OUTPUT_RGBA]')
    worker,cc,val=map(Path,sys.argv[1:4]);fifo,fp,verts,png=map(Path,sys.argv[4:8])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    assert hashlib.sha256(png.read_bytes()).hexdigest()=='95589b70b1030682a1c47f40433d0a0e4cd9d49517e59819e1e576457e5be99d'
    expected=np.array(Image.open(png));assert expected.shape==(480,720,4) and np.all(expected[:,:,3]==255)
    public_rgb(fs[2],expected[:,:,:3])
    p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
    assert p.source=='col0' and p.lanes==(0,1,2,3)
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);args=[worker,'scope','3']
        src,_=call(args+['vertex',fifo,fp,verts]);vs=build(src.decode('ascii'),'vert',root,cc,val)
        normal=p.glsl();assert normal.count('target=col0.xyzw;')==1
        actual=None
        for control in (False,True):
            # Alpha 1 is test-only coverage witness, NOT original guest FP.
            frag=normal.replace('target=col0.xyzw;','target=vec4(col0.xyz,1);') if control else normal
            f=build(frag,'frag',root,cc,val)
            out=root/'probe.rgba'
            _,diag=call(args+['render',fifo,fp,verts,vs,f,out]);image=out.read_bytes()
            assert len(image)==1280*720*4
            print(diag.strip(),flush=True)
            a=np.frombuffer(image,dtype=np.uint8).reshape((720,1280,4))
            smooth_oracle(fs[2],a,control)
            if control:
                assert np.array_equal(a[:,:,:3],actual[:,:,:3]),'coverage control changes RGB'
            else:
                actual=a
                wrong=a.copy();row,col=np.argwhere(~np.all(wrong==64,axis=-1))[0];wrong[row,col,3]=255
                try:smooth_oracle(fs[2],wrong)
                except AssertionError:print('negative nonzero guest alpha rejected')
                else:raise AssertionError('bad guest alpha escaped oracle')
                if len(sys.argv)==9:
                    with Path(sys.argv[8]).open('xb') as f:f.write(image)
    print('Independent smooth LOOP scope only; smooth polygon scope 10 remains unsupported; no guest GET/flip')
if __name__=='__main__':main()
