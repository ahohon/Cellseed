"""Experimental mathematical-model verification, deliberately not exact RSX."""
from pathlib import Path
import hashlib,sys,tempfile
import numpy as np
from PIL import Image
from point_probe import call
from smooth_polygon_fraction_oracle import model

def main():
    if len(sys.argv)!=6:raise SystemExit('experimental_polygon_smooth_test.py CPU_WORKER FIFO FP VERTICES EXPECTED_PNG')
    cpu,fifo,fp,verts,png=map(Path,sys.argv[1:]);v=verts.read_bytes()
    fs=(fifo.read_bytes(),fp.read_bytes(),v,png.read_bytes())
    hashes=('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9','95589b70b1030682a1c47f40433d0a0e4cd9d49517e59819e1e576457e5be99d')
    for b,h in zip(fs,hashes):assert hashlib.sha256(b).hexdigest()==h
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        for opaque in (False,True):
            c,z=root/'color.argb',root/'depth.z24s8'
            out,_=call([cpu,fifo,fp,verts,c,z]+(['--opaque'] if opaque else []));print(out.decode().strip(),flush=True)
            actual=np.frombuffer(c.read_bytes(),dtype=np.uint8).reshape((720,1280,4))[:,:,[1,2,3,0]]
            depth=np.frombuffer(z.read_bytes(),dtype='>u4').reshape((720,1280))
            expected,ed,cov,n,part,full,ties=model(v,1280,720,opaque)
            assert (n,part,full,ties)==(25064,364,24700,0)
            assert np.array_equal(actual,expected),('experimental RGBA mismatches',np.count_nonzero(np.any(actual!=expected,axis=-1)),np.argwhere(np.any(actual!=expected,axis=-1))[:8])
            assert np.array_equal(depth,ed)
            print(f'IDEAL MODEL exact C++ vs independent rational oracle opaque={opaque}: 921600/921600 RGBA and depth; RGBA SHA {hashlib.sha256(actual.tobytes()).hexdigest()}, ARGB SHA {hashlib.sha256(c.read_bytes()).hexdigest()}, depth SHA {hashlib.sha256(z.read_bytes()).hexdigest()}',flush=True)
            if opaque:
                assert np.array_equal(previous[:,:,:3],actual[:,:,:3])
                assert np.count_nonzero((cov>0)&(actual[:,:,3]>0)&(actual[:,:,3]<255))==344
                assert np.count_nonzero((cov>0)&(actual[:,:,3]==0))==8
            else:previous=actual
    # Separate 720x480 ideal model vs reference artifact, not C++ 720p
    # output resampling. Explicit experimental blocker/evidence.
    ref=np.array(Image.open(png));assert ref.shape==(480,720,4) and np.all(ref[:,:,3]==255)
    rgba,_,cov,n,part,full,ties=model(v,720,480)
    ys,xs=np.where(cov>0);roi=(slice(ys.min()-2,ys.max()+3),slice(xs.min()-2,xs.max()+3))
    r=ref[roi][:,:,:3];a=rgba[roi][:,:,:3];m=cov[roi]>0;e=np.any(r!=64,axis=-1);both=m&e
    exact=np.count_nonzero(np.all(a[both]==r[both],axis=-1))
    assert (n,part,full,ties)==(9432,200,9232,83) and e.sum()==9404 and np.count_nonzero(m&~e)==28 and np.count_nonzero(e&~m)==0 and exact==3840
    print(f'UNCALIBRATED public ROI comparison: ideal={n} expected={e.sum()} extra=28 missed=0 exact RGB={exact}/{both.sum()}; public alpha opaque, guest alpha zero. Physical depth/coverage unknown.',flush=True)
    print('EXPERIMENTAL mathematical model PASS only; exact renderer dispatch must continue refusing scope10.')
if __name__=='__main__':main()
