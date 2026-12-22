"""Isolated actual published TRIANGLES/STRIP/FAN scopes with analytic oracle."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from point_probe import call, build, bind, words

# Each scope starts from the diagnostic clear and raster defaults; never
# combine the scopes into a purported guest framebuffer.
def oracle(blob, scope, image, explicit_tris=None, vertex_range=None, coverage_mask=None):
    start,count=vertex_range if vertex_range is not None else (16+8*(scope-4),8)
    p=[];c=[]
    for i in range(start,start+count):
        v=blob[16*i:16*(i+1)]
        x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
        p.append((640*(x+1),360*(1-y)));c.append(tuple(v[12:]))
    if explicit_tris is not None:tris=explicit_tris
    elif scope==4: tris=[(0,1,2),(3,4,5)] # incomplete suffix 6,7 discarded
    elif scope==5: tris=[(i,i+1,i+2) for i in range(6)]
    else: tris=[(0,i,i+1) for i in range(1,7)]
    a=np.frombuffer(image,dtype=np.uint8).reshape((720,1280,4))
    x,y=np.meshgrid(np.arange(1280)+.5,np.arange(720)+.5)
    allowed=np.zeros((720,1280),dtype=bool)
    remaining=np.ones_like(allowed)
    edge=np.zeros_like(allowed)
    strict=np.zeros_like(allowed)
    interior=np.zeros_like(allowed)
    # Pixel-center uncertainty band 0.02 px, conservative vs subpixel
    # snapping for the observed CPU ICD (8 subpixel bits). For interpolants
    # use a separately bounded 0.05 byte error margin, then permit only
    # floor/ceil of that narrow real interval, not arbitrary +/-1.
    nondegenerate=0
    for tri in tris:
        v=np.array([p[i] for i in tri],dtype=float)
        colors=np.array([c[i] for i in tri],dtype=float)
        matrix=np.array([v[:,0],v[:,1],np.ones(3)])
        if abs(np.linalg.det(matrix))<1e-8:continue # zero area, no fragments in fill mode
        nondegenerate+=1
        inv=np.linalg.inv(matrix)
        bary=np.stack([inv[j,0]*x+inv[j,1]*y+inv[j,2] for j in range(3)],axis=-1)
        dist=bary/np.linalg.norm(inv[:,:2],axis=1)
        possible=np.all(dist>=-.02,axis=-1)
        certain=np.all(dist>.02,axis=-1)
        if coverage_mask is not None:possible&=coverage_mask;certain&=coverage_mask
        uncertain=possible&~certain&remaining
        edge|=uncertain
        real=bary@colors
        lo=np.maximum(0,np.floor(real-.05))
        hi=np.minimum(255,np.ceil(real+.05))
        constant=np.all(colors==colors[0],axis=0)
        lo[:,:,constant]=colors[0,constant]
        hi[:,:,constant]=colors[0,constant]
        match=np.all((a>=lo)&(a<=hi),axis=-1)
        exact=np.all(a==np.clip(np.floor(real+.5),0,255),axis=-1)
        allowed|=remaining&possible&match
        new_inside=remaining&certain&~edge
        interior|=new_inside
        strict|=new_inside&exact
        # Depth LESS; all guest vertices produce equal depth. Certain
        # earlier hits block later triangles; boundary hits may win or lose.
        remaining&=~certain
    clear=np.all(a==64,axis=-1)
    allowed|=remaining&clear
    exterior=remaining&~edge
    assert np.all(allowed),('wrong pixels',scope,np.count_nonzero(~allowed),np.argwhere(~allowed)[:10])
    assert np.all(clear[exterior])
    assert interior.sum()>(1000 if coverage_mask is None else 100) and exterior.sum()>800000
    print(f'scope={scope} assembled={len(tris)} nondegenerate={nondegenerate} certain_interiors={interior.sum()} strict_nearest={strict.sum()} exact_clear_exterior={exterior.sum()} edge_band={edge.sum()} coverage={np.count_nonzero(~clear)} bounded_valid={allowed.sum()}/{allowed.size} sha256={hashlib.sha256(image).hexdigest()}')

def main():
    if len(sys.argv)!=7:raise SystemExit('triangle_probe.py WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES')
    worker,cc,val=map(Path,sys.argv[1:4]);fifo,fp,verts=map(Path,sys.argv[4:7])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
    assert p.source=='col0' and p.lanes==(0,1,2,3)
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);f=build(p.glsl(),'frag',root,cc,val)
        first=None
        for scope in (4,5,6):
            args=[worker,'scope',str(scope)]
            src,_=call(args+['vertex',fifo,fp,verts])
            if first is None:first=src
            else:assert first==src,'unexpected changed guest VP'
            vs=build(src.decode('ascii'),'vert',root,cc,val)
            out=root/'probe.rgba'
            _,diag=call(args+['render',fifo,fp,verts,vs,f,out])
            image=out.read_bytes();assert len(image)==1280*720*4
            print(diag.strip());oracle(fs[2],scope,image)
            if scope==4:
                wrong=bytearray(image);wrong[0]=0
                try:oracle(fs[2],scope,wrong)
                except AssertionError:print('negative exterior mutation rejected')
                else:raise AssertionError('mutated output escaped oracle')
    print('3 independently rendered published triangle scopes; no guest GET/flip')
if __name__=='__main__':main()
