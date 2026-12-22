"""Actual published LINES and LINE_STRIP: explicit rectangular host raster."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from point_probe import call, build, bind, words

def oracle(blob,scope,image):
    p=[];c=[]
    for i in range(4*scope,4*scope+4):
        v=blob[16*i:16*(i+1)]
        x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
        p.append((640*(x+1),360*(1-y)));c.append(tuple(v[12:]))
    segs=[(0,1),(2,3)] if scope==1 else [(0,1),(1,2),(2,3)]
    p=np.array(p);c=np.array(c)
    a=np.frombuffer(image,dtype=np.uint8).reshape((720,1280,4))
    x,y=np.meshgrid(np.arange(1280)+.5,np.arange(720)+.5)
    allowed=np.zeros((720,1280),dtype=bool)
    remaining=np.ones_like(allowed);edge=np.zeros_like(allowed)
    strict=np.zeros_like(allowed);interior=np.zeros_like(allowed)
    band=.02
    half=0.5 if scope==1 else 2.5
    for i,j in segs:
        u=p[j]-p[i];length=np.linalg.norm(u)
        dx,dy=x-p[i,0],y-p[i,1]
        along=(dx*u[0]+dy*u[1])/length
        perpendicular=np.abs(dx*u[1]-dy*u[0])/length
        dist=np.minimum(np.minimum(along,length-along),half-perpendicular)
        possible=dist>=-band;certain=dist>band
        if scope==1:
            # Vulkan rectangular stipple increments at each 1px interval,
            # factor 3, 16-bit least-significant-first pattern, reset each list segment.
            low=np.floor((along-band)/3).astype(np.int32)%16
            high=np.floor((along+band)/3).astype(np.int32)%16
            onlow=((0x1234>>low)&1).astype(bool);onhigh=((0x1234>>high)&1).astype(bool)
            possible&=onlow|onhigh
            certain&=onlow&onhigh
        edge|=remaining&possible&~certain
        real=c[i]+(along/length)[:,:,None]*(c[j]-c[i])
        lo=np.maximum(0,np.floor(real-.05));hi=np.minimum(255,np.ceil(real+.05))
        constant=c[i]==c[j];lo[:,:,constant]=c[i,constant];hi[:,:,constant]=c[i,constant]
        match=np.all((a>=lo)&(a<=hi),axis=-1)
        exact=np.all(a==np.clip(np.floor(real+.5),0,255),axis=-1)
        allowed|=remaining&possible&match
        new_inside=remaining&certain&~edge
        interior|=new_inside;strict|=new_inside&exact
        remaining&=~certain
    clear=np.all(a==64,axis=-1);allowed|=remaining&clear
    exterior=remaining&~edge
    assert np.all(allowed),('wrong pixels',scope,np.count_nonzero(~allowed),np.argwhere(~allowed)[:10])
    assert np.all(clear[exterior])
    colored=np.count_nonzero(~clear)
    assert colored>40 and exterior.sum()>900000
    if scope==1:
        # The horizontal endpoints are within .001 pixel of integer screen
        # coordinates. Hence the width-1 rectangle straddles two rows;
        # verify exact occupancy per column independently of chosen edge.
        # This detects absent/duplicated dashes, not just wrong colors.
        expected_count=0;point_colors=0
        for i,j in segs:
            x0,y0=np.rint(p[i]).astype(int);x1,y1=np.rint(p[j]).astype(int)
            assert abs(p[i,0]-x0)<.001 and abs(p[j,0]-x1)<.001
            assert abs(p[i,1]-y0)<.001 and abs(p[j,1]-y1)<.001 and y0==y1
            for col in range(x0,x1):
                on=(0x1234>>(((col-x0)//3)%16))&1
                pair=a[y0-1:y0+1,col,:];occupied=~np.all(pair==64,axis=-1)
                assert occupied.sum()==on,('missing/extra stipple sample',col,y0,on,pair)
                expected_count+=on
                if on:
                    t=(col+.5-p[i,0])/(p[j,0]-p[i,0])
                    expected=np.floor(c[i]+t*(c[j]-c[i])+.5)
                    point_colors+=np.all(pair[occupied][0]==expected)
        assert colored==expected_count
        print(f'stipple exact column coverage {expected_count}/{expected_count}; strict nearest colored {point_colors}/{expected_count}')
    else:
        assert interior.sum()>1000
    print(f'scope={scope} segments={len(segs)} certain_interiors={interior.sum()} strict_nearest={strict.sum()} exact_clear_exterior={exterior.sum()} edge_band={edge.sum()} coverage={colored} bounded_valid={allowed.sum()}/{allowed.size} sha256={hashlib.sha256(image).hexdigest()}')

def main():
    if len(sys.argv)!=7:raise SystemExit('line_probe.py WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES')
    worker,cc,val=map(Path,sys.argv[1:4]);fifo,fp,verts=map(Path,sys.argv[4:7])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
    assert p.source=='col0' and p.lanes==(0,1,2,3)
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);f=build(p.glsl(),'frag',root,cc,val)
        for scope in (1,2):
            args=[worker,'scope',str(scope)]
            src,_=call(args+['vertex',fifo,fp,verts])
            vs=build(src.decode('ascii'),'vert',root,cc,val)
            out=root/'probe.rgba'
            _,diag=call(args+['render',fifo,fp,verts,vs,f,out])
            image=out.read_bytes();assert len(image)==1280*720*4
            print(diag.strip(),flush=True);oracle(fs[2],scope,image)
            if scope==1:
                wrong=np.frombuffer(image,dtype=np.uint8).copy().reshape(720,1280,4)
                row,col=np.argwhere(~np.all(wrong==64,axis=-1))[0]
                wrong[row,col,:]=64
                try:oracle(fs[2],scope,wrong.tobytes())
                except AssertionError:print('negative missing stipple sample rejected')
                else:raise AssertionError('missing stipple sample escaped oracle')
    print('Independent published line scopes only; no guest GET/flip')
if __name__=='__main__':main()
