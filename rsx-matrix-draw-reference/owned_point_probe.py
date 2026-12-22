"""Owned POINTS source vs exact private CPU color and depth writeback oracle."""
from pathlib import Path
import struct,sys,tempfile
import numpy as np
from point_probe import call, build, bind, words

def packet(m,*v):
    return struct.pack('>'+str(len(v)+1)+'I',len(v)<<18|m,*v)
def f(x):return struct.unpack('>I',struct.pack('>f',x))[0]
def main():
    if len(sys.argv)!=5:raise SystemExit('owned_point_probe.py WORKER CPU_TEST GLSLANG SPIRV_VAL')
    worker,cpu,cc,val=map(Path,sys.argv[1:]);base=Path(__file__).resolve().parents[1]
    vp=bytes.fromhex((base/'vp-mov-reference/matrix.hex').read_text())
    fp=bytes.fromhex((base/'fp-mov-reference/identity.hex').read_text())
    data=bytearray([0xcd])*0x1200
    centers=[(3,4),(10,4),(3,11),(10,11)]
    colors=[(17,39,201,255),(255,7,0,151),(128,255,1,0),(255,0,255,255)]
    for i,((x,y),c) in enumerate(zip(centers,colors)):
        data[(i+1)*24:(i+1)*24+12]=struct.pack('>3f',(x+.5)/8-1,1-(y+.5)/8,-1)
        data[0x1000+(i+1)*8:0x1000+(i+1)*8+4]=bytes(c)
    matrix=[1 if i%5==0 else 0 for i in range(16)]
    fifo=packet(0x324,0x01010101)+packet(0x1e9c,0,0)+packet(0xb80,*struct.unpack('>20I',vp))+packet(0x1ff0,9)+packet(0x1ef8,0x20ffff)
    fifo+=packet(0x1efc,0,*map(f,matrix))+packet(0x1740,0x1832)+packet(0x1680,0x4000)+packet(0x174c,0x844)+packet(0x168c,0x5000)
    fifo+=packet(0x8e4,0x6001)+packet(0x1ff4,0x21)+packet(0x1d60,0x02000440)+packet(0x1ee0,f(3))+packet(0x1808,1)+packet(0x1814,0x03000001)+packet(0x1808,0)
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);files=[root/x for x in ('fifo.bin','fp.bin','vertices.bin')]
        for p,b in zip(files,(fifo,fp,data)):p.write_bytes(b)
        c,z=root/'cpu-color.bin',root/'cpu-depth.bin'
        result,_=call([cpu,c,z]);print(result.decode().strip())
        argb=c.read_bytes();depth=z.read_bytes()
        assert len(argb)==15*128+64 and len(depth)==16*64
        rgba=np.full((720,1280,4),64,dtype=np.uint8)
        expect=np.full((16,16,4),64,dtype=np.uint8)
        for (x,y),col in zip(centers,colors):expect[y-1:y+2,x-1:x+2]=col
        for y in range(16):
            row=np.frombuffer(argb[y*128:y*128+64],dtype=np.uint8).reshape((16,4))
            rgba[y,:16]=row[:,[1,2,3,0]]
            for x in range(16):
                old=struct.unpack_from('>I',depth,(y*16+x)*4)[0]
                written=np.any(expect[y,x]!=64)
                assert old==(0 if written else 0xffffff00)|((x+3*y)&255)
            if y<15:assert argb[y*128+64:(y+1)*128]==bytes([0xa5])*64
        assert np.array_equal(rgba[:16,:16],expect)
        shader,_=call([worker,'vertex',*files]);vs=build(shader.decode('ascii'),'vert',root,cc,val)
        program=bind(words(0x000408e4,1,0x00041d60,0x02000440),fp)
        frag=build(program.glsl(),'frag',root,cc,val);out=root/'gpu.rgba'
        _,diag=call([worker,'render',*files,vs,frag,out]);print(diag.strip())
        gpu=np.frombuffer(out.read_bytes(),dtype=np.uint8).reshape((720,1280,4))
        exact=np.all(gpu==rgba,axis=-1);assert np.all(exact),np.argwhere(~exact)
        print(f'owned POINTS CPU/GPU exact RGBA {exact.sum()}/{exact.size}; 16x16 target 256/256, 36 colored, CPU BE depth and padding separately exact')
if __name__=='__main__':main()
