"""Actual published convex polygon fill and polygon point mode."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from PIL import Image
from point_probe import call, build, bind, words
from triangle_probe import oracle
from quad_probe import expected_reference

def fan(pivot):
    return [(pivot,(pivot+i)%6,(pivot+i+1)%6) for i in range(1,5)]

def points(blob,image,w,h,reference=False):
    # Physical expected PNG uses opaque alpha; actual Vulkan image retains
    # guest alpha zero. The public reference tests only RGB.
    p=[];c=[]
    for i in range(90,96):
        v=blob[16*i:16*(i+1)]
        x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
        p.append((w/2*(x+1),h/2*(1-y)))
        c.append(tuple(v[12:15] if reference else v[12:]))
    a=image
    x,y=np.meshgrid(np.arange(w)+.5,np.arange(h)+.5)
    valid=np.zeros((h,w),bool)
    clear=np.all(a==64,axis=-1)
    for (px,py),col in zip(p,c):
        candidate=(abs(x-px)<=.52)&(abs(y-py)<=.52)
        assert not np.any(candidate&valid)
        # Precisely one width-one sample, possibly on one of multiple
        # candidate edge rows/columns. Exact source color, not tolerance.
        picked=candidate&~clear
        assert np.count_nonzero(picked)==1,('missing/extra polygon point',px,py)
        assert np.all(a[picked]==col),('wrong point color',px,py)
        valid|=candidate
    if reference:
        # Public image also contains other scopes. Verify only this scope's
        # bounding rectangle, not unrelated rendered fragments.
        roi=(x>=min(v[0] for v in p)-2)&(x<=max(v[0] for v in p)+2)&(y>=min(v[1] for v in p)-2)&(y<=max(v[1] for v in p)+2)
        assert np.all(clear[roi&~valid])
        print(f'public expected polygon points 6/6 exact colors, {np.count_nonzero(roi&~valid)} exterior clear ROI pixels')
    else:
        assert np.all(clear[~valid])
        assert np.count_nonzero(~clear)==6
        print(f'polygon points 6/6 exact colors/occupancy, {np.count_nonzero(~valid)} outside candidates exact clear, all {w*h} pixels validated')

def main():
    if len(sys.argv)!=8:raise SystemExit('polygon_probe.py WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES EXPECTED_PNG')
    worker,cc,val=map(Path,sys.argv[1:4]);fifo,fp,verts,png=map(Path,sys.argv[4:8])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    assert hashlib.sha256(png.read_bytes()).hexdigest()=='95589b70b1030682a1c47f40433d0a0e4cd9d49517e59819e1e576457e5be99d'
    expected=np.array(Image.open(png));assert expected.shape==(480,720,4) and np.all(expected[:,:,3]==255)
    expected=expected[:,:,:3]
    for pivot in range(6):
        hit,total=expected_reference(fs[2],9,expected,pivot,explicit_tris=fan(pivot),vertex_range=(78,6))
        assert hit==total and total>9000 if pivot==0 else hit<total//2
    points(fs[2],expected,720,480,True)
    p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
    assert p.source=='col0' and p.lanes==(0,1,2,3)
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);f=build(p.glsl(),'frag',root,cc,val)
        for scope in (9,11):
            args=[worker,'scope',str(scope)]
            src,_=call(args+['vertex',fifo,fp,verts]);vs=build(src.decode('ascii'),'vert',root,cc,val)
            out=root/'probe.rgba'
            _,diag=call(args+['render',fifo,fp,verts,vs,f,out]);image=out.read_bytes()
            assert len(image)==1280*720*4
            print(diag.strip(),flush=True)
            if scope==9:
                oracle(fs[2],scope,image,fan(0),(78,6))
                try:oracle(fs[2],scope,image,fan(1),(78,6))
                except AssertionError:print('negative alternative polygon fan rejected')
                else:raise AssertionError('alternate polygon fan escaped oracle')
            else:
                a=np.frombuffer(image,dtype=np.uint8).reshape((720,1280,4))
                points(fs[2],a,1280,720)
                print('polygon point raw sha256',hashlib.sha256(image).hexdigest())
                wrong=a.copy();row,col=np.argwhere(~np.all(wrong==64,axis=-1))[0];wrong[row,col,:]=64
                try:points(fs[2],wrong,1280,720)
                except AssertionError:print('negative missing polygon point rejected')
                else:raise AssertionError('missing point escaped oracle')
    print('Independent published polygon scopes only; no guest GET/flip')
if __name__=='__main__':main()
