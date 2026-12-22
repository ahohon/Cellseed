"""Actual published first POINTS private CPU vs isolated Vulkan oracle."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from point_probe import call,build,bind,words
def main():
    if len(sys.argv)!=8:raise SystemExit('original_point_cpu.py CPU_WORKER GPU_WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES')
    cpu,gpu,cc,val=map(Path,sys.argv[1:5]);fifo,fp,verts=map(Path,sys.argv[5:8])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);c,z=root/'color.argb',root/'depth.z24s8'
        result,_=call([cpu,fifo,fp,verts,c,z]);print(result.decode().strip())
        argb=np.frombuffer(c.read_bytes(),dtype=np.uint8).reshape((720,1280,4))
        rgba=argb[:,:,[1,2,3,0]]
        depth=np.frombuffer(z.read_bytes(),dtype='>u4').reshape((720,1280))
        expected=np.full(rgba.shape,64,dtype=np.uint8)
        expected_z=np.full(depth.shape,0xffffff00,dtype=np.uint32)
        # Exact llvmpipe top/left point-edge rule, deduced from known
        # independent Vulkan probe and actual source centers; not PS3 claim.
        for i in range(4):
            v=fs[2][16*i:16*(i+1)]
            x,y,z0=struct.unpack('>3f',v[:12]);assert z0==-1
            px,py=round(640*(x+1)),round(360*(1-y))
            assert abs(640*(x+1)-px)<.001 and abs(360*(1-y)-py)<.001
            expected[py-3:py+2,px-3:px+2]=tuple(v[12:])
            expected_z[py-3:py+2,px-3:px+2]=0
        assert np.array_equal(rgba,expected) and np.array_equal(depth,expected_z),'CPU exact color/depth independent geometry mismatch'
        shader,_=call([gpu,'vertex',fifo,fp,verts]);vs=build(shader.decode('ascii'),'vert',root,cc,val)
        p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
        frag=build(p.glsl(),'frag',root,cc,val);out=root/'gpu.rgba'
        _,diag=call([gpu,'render',fifo,fp,verts,vs,frag,out]);print(diag.strip())
        raw=out.read_bytes();assert hashlib.sha256(raw).hexdigest()=='375f4f92efbba622df8d1370489ce4cc16674a979cafed6e9ff13923bef3e1e7'
        actual=np.frombuffer(raw,dtype=np.uint8).reshape((720,1280,4))
        assert np.array_equal(actual,rgba)
        print(f'original first POINTS CPU/Vulkan exact RGBA {1280*720}/{1280*720}; CPU Z24S8 exact same pixel count; 100 lit/depth writes, 921500 clear. ARGB SHA {hashlib.sha256(c.read_bytes()).hexdigest()} depth SHA {hashlib.sha256(z.read_bytes()).hexdigest()}')
if __name__=='__main__':main()
