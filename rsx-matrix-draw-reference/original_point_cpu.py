"""Actual published first POINTS private CPU vs isolated Vulkan oracle."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from point_probe import call,build,bind,words
def main():
    lines=len(sys.argv)>1 and sys.argv[1]=='--lines'
    if lines:del sys.argv[1]
    if len(sys.argv)!=8:raise SystemExit('original_point_cpu.py CPU_WORKER GPU_WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES')
    cpu,gpu,cc,val=map(Path,sys.argv[1:5]);fifo,fp,verts=map(Path,sys.argv[5:8])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);c,z=root/'color.argb',root/'depth.z24s8'
        result,_=call([cpu,fifo,fp,verts,c,z]+(['lines'] if lines else []));print(result.decode().strip())
        argb=np.frombuffer(c.read_bytes(),dtype=np.uint8).reshape((720,1280,4))
        rgba=argb[:,:,[1,2,3,0]]
        depth=np.frombuffer(z.read_bytes(),dtype='>u4').reshape((720,1280))
        expected=np.full(rgba.shape,64,dtype=np.uint8)
        expected_z=np.full(depth.shape,0xffffff00,dtype=np.uint32)
        # Exact llvmpipe top/left point-edge rule, deduced from known
        # independent Vulkan probe and actual source centers; not PS3 claim.
        if lines:
            # Independent line reference uses exact rational interpolation
            # from original source bytes, stipple bit and integer sample
            # centers; coverage selects the measured host top row.
            for i,j in [(4,5),(6,7)]:
                va,vb=fs[2][16*i:16*(i+1)],fs[2][16*j:16*(j+1)]
                ax,ay,az=struct.unpack('>3f',va[:12]);bx,by,bz=struct.unpack('>3f',vb[:12]);assert az==bz==-1
                x0,x1=round(640*(ax+1)),round(640*(bx+1))
                y0,y1=round(360*(1-ay)),round(360*(1-by))
                assert x1-x0==128 and y0==y1
                for x in range(x0,x1):
                    column=x-x0
                    if not (0x1234>>(column//3%16))&1:continue
                    from fractions import Fraction
                    t=Fraction(2*column+1,256)
                    expected[y0-1,x]=tuple(int(Fraction(a)*(1-t)+Fraction(b)*t+Fraction(1,2)) for a,b in zip(va[12:],vb[12:]))
                    expected_z[y0-1,x]=0
        else:
            for i in range(4):
                v=fs[2][16*i:16*(i+1)]
                x,y,z0=struct.unpack('>3f',v[:12]);assert z0==-1
                px,py=round(640*(x+1)),round(360*(1-y))
                assert abs(640*(x+1)-px)<.001 and abs(360*(1-y)-py)<.001
                expected[py-3:py+2,px-3:px+2]=tuple(v[12:])
                expected_z[py-3:py+2,px-3:px+2]=0
        assert np.array_equal(rgba,expected) and np.array_equal(depth,expected_z),'CPU exact color/depth independent geometry mismatch'
        args=[gpu]+(['scope','1'] if lines else [])
        shader,_=call(args+['vertex',fifo,fp,verts]);vs=build(shader.decode('ascii'),'vert',root,cc,val)
        p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
        frag=build(p.glsl(),'frag',root,cc,val);out=root/'gpu.rgba'
        _,diag=call(args+['render',fifo,fp,verts,vs,frag,out]);print(diag.strip())
        raw=out.read_bytes();assert hashlib.sha256(raw).hexdigest()==('36cfb2cdb7e65e385488549ea06a68864ef116dd7f37415b3e6e638697609454' if lines else '375f4f92efbba622df8d1370489ce4cc16674a979cafed6e9ff13923bef3e1e7')
        actual=np.frombuffer(raw,dtype=np.uint8).reshape((720,1280,4))
        assert np.array_equal(actual,rgba)
        count=int(np.count_nonzero(expected_z==0));assert count==(84 if lines else 100)
        print(f'original {"stippled LINES" if lines else "first POINTS"} CPU/Vulkan exact RGBA {1280*720}/{1280*720}; CPU Z24S8 exact same pixel count; {count} lit/depth writes, {1280*720-count} clear. ARGB SHA {hashlib.sha256(c.read_bytes()).hexdigest()} depth SHA {hashlib.sha256(z.read_bytes()).hexdigest()}')
if __name__=='__main__':main()
