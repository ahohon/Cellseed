"""Actual published quad scopes with independent assembly + pixel oracle."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from PIL import Image
from point_probe import call, build, bind, words
from triangle_probe import oracle

def assemble(scope,variant,reverse=False):
    # Independent perimeter construction followed by diagonal selection.
    # Variant 0 is diagonal a-c, variant 1 is b-d.
    quads=[(i,i+1,i+3,i+2) for i in (0,2,4)] if scope==7 else [(0,1,2,3),(4,5,6,7)]
    tris=[]
    for a,b,c,d in quads:
        pair=[(a,b,c),(a,c,d)] if variant==0 else [(a,b,d),(b,c,d)]
        tris.extend(pair[::-1] if reverse else pair)
    return tris

def expected_reference(blob,scope,expected,variant,reverse=False,explicit_tris=None,vertex_range=None):
    # Independent corroborating comparison against the public project's
    # 720x480 RGB expected image. Its provenance isn't a local console
    # capture, and its alpha is opaque. Use conservative 2px edge exclusion
    # and report absolute color residuals, not exact equality.
    p=[];c=[]
    start,count=vertex_range if vertex_range is not None else (16+8*(scope-4),8)
    for i in range(start,start+count):
        v=blob[16*i:16*(i+1)]
        x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
        p.append((360*(x+1),240*(1-y)));c.append(tuple(v[12:15]))
    p=np.array(p);c=np.array(c)
    x,y=np.meshgrid(np.arange(720)+.5,np.arange(480)+.5)
    box=(x>=p[:,0].min()-2)&(x<=p[:,0].max()+2)&(y>=p[:,1].min()-2)&(y<=p[:,1].max()+2)
    out=np.full(expected.shape,64.,dtype=float)
    remaining=np.ones(x.shape,bool);edge=np.zeros(x.shape,bool)
    for tri in explicit_tris if explicit_tris is not None else assemble(scope,variant,reverse):
        v=p[list(tri)];col=c[list(tri)]
        inv=np.linalg.inv(np.array([v[:,0],v[:,1],np.ones(3)]))
        bary=np.stack([inv[j,0]*x+inv[j,1]*y+inv[j,2] for j in range(3)],axis=-1)
        dist=bary/np.linalg.norm(inv[:,:2],axis=1)
        possible=np.all(dist>=-2,axis=-1);certain=np.all(dist>2,axis=-1)
        edge|=possible&~certain&remaining
        inside=np.all(dist>=0,axis=-1)&remaining
        out[inside]=(bary@col)[inside]
        remaining&=~inside
    mask=box&~edge
    delta=np.abs(out-expected)[mask];valid=np.count_nonzero(np.all(delta<=2,axis=-1))
    print(f'public expected RGB scope={scope} diagonal={variant} reverse={reverse}: {valid}/{mask.sum()} within 2 bytes; MAE={delta.mean():.6f} max={delta.max():.6f}')
    return valid,int(mask.sum())

def main():
    if len(sys.argv)!=8:raise SystemExit('quad_probe.py WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES EXPECTED_PNG')
    worker,cc,val=map(Path,sys.argv[1:4]);fifo,fp,verts,png=map(Path,sys.argv[4:8])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    assert hashlib.sha256(png.read_bytes()).hexdigest()=='95589b70b1030682a1c47f40433d0a0e4cd9d49517e59819e1e576457e5be99d'
    expected=np.array(Image.open(png));assert expected.shape==(480,720,4) and np.all(expected[:,:,3]==255)
    expected=expected[:,:,:3]
    p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
    assert p.source=='col0' and p.lanes==(0,1,2,3)
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);f=build(p.glsl(),'frag',root,cc,val)
        for scope,variant in [(7,1),(8,0)]:
            hit,total=expected_reference(fs[2],scope,expected,variant)
            assert hit==total and total>10000
            hit,total=expected_reference(fs[2],scope,expected,1-variant)
            assert hit<total//2,'alternative diagonal failed to discriminate'
            if scope==8:
                hit,total=expected_reference(fs[2],scope,expected,variant,True)
                assert hit<total,'reverse order failed to discriminate'
            args=[worker,'scope',str(scope)]
            src,_=call(args+['vertex',fifo,fp,verts]);vs=build(src.decode('ascii'),'vert',root,cc,val)
            out=root/'probe.rgba'
            _,diag=call(args+['render',fifo,fp,verts,vs,f,out]);image=out.read_bytes()
            assert len(image)==1280*720*4
            print(diag.strip(),flush=True);oracle(fs[2],scope,image,assemble(scope,variant))
            try:oracle(fs[2],scope,image,assemble(scope,1-variant))
            except AssertionError:print('negative alternative diagonal rejected by strict render oracle')
            else:raise AssertionError('alternate diagonal escaped oracle')
    print('Independent published quad scopes only; no guest GET/flip')
if __name__=='__main__':main()
