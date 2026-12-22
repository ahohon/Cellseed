"""One ordered shared host attachment for twelve actual published scopes."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from point_probe import call, build, bind, words

# Each of these exact hashes was independently validated by its respective
# point/line/triangle/quad/polygon oracle, not inferred from ordered replay.
HASHES={
    0:'375f4f92efbba622df8d1370489ce4cc16674a979cafed6e9ff13923bef3e1e7',
    1:'36cfb2cdb7e65e385488549ea06a68864ef116dd7f37415b3e6e638697609454',
    2:'bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401',
    4:'0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4',
    5:'336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b',
    6:'99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34',
    7:'77aa7c6deed50c04a625347808e29324b49369edf0fddc611cbe91c60d8d73d5',
    8:'01170365e1cfa26b38584e8906d5342cb3b85afc330b72c04d2a5fc992c4210f',
    9:'82690a5c32ad7277c512588be44fa86a6dc69b99cb1889707515da2538be28dc',
    11:'f2a5133e3ef3f3cf1725f5a84fbda2b413765b24cce0c35a043fa5f4d0c53abf',
    12:'c2e93314366ff453a87f7668ff11da51607912abe7223f8b1154430a6dd02079',
    13:'360ca052bc9d5d97a94d138e44d55ecdc5690237cd2aefe14a092c1298e97f21',
}

def main():
    smooth=len(sys.argv)>1 and sys.argv[1]=='--include-smooth'
    if smooth:del sys.argv[1]
    hashes=HASHES if not smooth else dict(sorted({**HASHES,3:'f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1'}.items()))
    if len(sys.argv) not in (7,8):raise SystemExit('ordered_probe.py WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES [OUTPUT_RGBA]')
    worker,cc,val=map(Path,sys.argv[1:4]);fifo,fp,verts=map(Path,sys.argv[4:7])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
    assert p.source=='col0' and p.lanes==(0,1,2,3)
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        for folder in ('ordinary','stipple','control'):(root/folder).mkdir()
        src,_=call([worker,'vertex',fifo,fp,verts])
        vs=build(src.decode('ascii'),'vert',root,cc,val)
        ordinary=build(p.glsl(),'frag',root/'ordinary',cc,val)
        pattern=struct.unpack_from('>32I',fs[0],0x49c)
        raw,_=call([worker,'scope','13','stipple',fifo,fp,verts])
        rows=tuple(map(int,raw.split()))
        assert rows==pattern==tuple(1<<j for j in range(32))
        marker='void main(){';assert p.glsl().count(marker)==1
        stem='const uint rows[32]=uint[32]('+','.join(str(v)+'u' for v in rows)+');\n'
        stipple_src=p.glsl().replace(marker,stem+marker+'if(((rows[uint(gl_FragCoord.y)&31u]>>((uint(gl_FragCoord.x)&31u)^24u))&1u)==0u) discard;')
        stipple=build(stipple_src,'frag',root/'stipple',cc,val)
        # Test-only depth witness intentionally outputs magenta, never a
        # guest shader and never used in the actual replay attachment output.
        control=build('#version 450\nlayout(location=0) out vec4 target;\nvoid main(){target=vec4(1,0,1,1);}\n','frag',root/'control',cc,val)
        expected=np.full((720,1280,4),64,dtype=np.uint8)
        used=np.zeros((720,1280),dtype=bool)
        for i,digest in hashes.items():
            args=[worker]+(['scope',str(i)] if i else [])
            source,_=call(args+['vertex',fifo,fp,verts]);assert source==src
            out=root/'isolated.rgba'
            _,diag=call(args+['render',fifo,fp,verts,vs,stipple if i==13 else ordinary,out])
            raw=out.read_bytes();assert hashlib.sha256(raw).hexdigest()==digest
            rgba=np.frombuffer(raw,dtype=np.uint8).reshape((720,1280,4))
            active=np.any(rgba!=64,axis=-1)
            assert not np.any(used&active),'overlapping isolated references require different oracle'
            used|=active;expected[active]=rgba[active]
            print(f'independent scope={i} hash={digest} colored={active.sum()}',flush=True)
        out=root/'ordered.rgba'
        _,diag=call([worker,'replay13' if smooth else 'replay',fifo,fp,verts,vs,ordinary,stipple,control,out])
        print(diag.strip(),flush=True)
        raw=out.read_bytes()
        assert len(raw)==1280*720*4
        actual=np.frombuffer(raw,dtype=np.uint8).reshape((720,1280,4))
        exact=np.all(actual==expected,axis=-1)
        assert np.all(exact),('ordered replay mismatch',np.count_nonzero(~exact),np.argwhere(~exact)[:10])
        print(f'ordered attachment exact {exact.sum()}/{exact.size}; colored {used.sum()}, clear {(~used).sum()}; sha256 {hashlib.sha256(raw).hexdigest()}')
        print('Actual isolated reference masks disjoint; retained depth independently checked with blocked magenta witness and fresh-depth positive control. Skipped smooth scopes '+('10' if smooth else '3,10')+'; incomplete guest input diagnostic, not a PS3 frame.')
        if len(sys.argv)==8:
            with Path(sys.argv[7]).open('xb') as f:f.write(raw)
if __name__=='__main__':main()
