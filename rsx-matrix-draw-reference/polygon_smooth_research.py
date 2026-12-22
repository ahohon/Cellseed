"""Research only: public smooth polygon vs analytic pixel-square intersection.

Not a rendering path and not a successful compatibility test. This
quantifies the mismatch that blocks admitting scope 10.
"""
from pathlib import Path
import hashlib,sys,struct
import numpy as np
from PIL import Image

def clip(poly,axis,k,sign):
    out=[]
    for a,b in zip(poly,poly[1:]+poly[:1]):
        da=sign*(a[axis]-k);db=sign*(b[axis]-k)
        if da>=0:out.append(a)
        if (da>=0)!=(db>=0):out.append(a+(b-a)*da/(da-db))
    return out

def area_centroid(poly):
    if len(poly)<3:return 0,np.zeros(2)
    q=np.array(poly);r=np.roll(q,-1,axis=0);cross=q[:,0]*r[:,1]-q[:,1]*r[:,0]
    s=cross.sum()
    if abs(s)<1e-10:return 0,np.zeros(2)
    return abs(s)/2,((q+r)*cross[:,None]).sum(0)/(3*s)

def main():
    if len(sys.argv)!=3:raise SystemExit('polygon_smooth_research.py CAPTURE_VERTS EXPECTED_PNG')
    verts,png=map(Path,sys.argv[1:]);b=verts.read_bytes()
    assert hashlib.sha256(b).hexdigest()=='6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9'
    assert hashlib.sha256(png.read_bytes()).hexdigest()=='95589b70b1030682a1c47f40433d0a0e4cd9d49517e59819e1e576457e5be99d'
    a=np.array(Image.open(png));assert a.shape==(480,720,4) and np.all(a[:,:,3]==255)
    a=a[:,:,:3]
    p=[];c=[]
    for i in range(84,90):
        v=b[16*i:16*(i+1)];x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
        p.append((360*(x+1),240*(1-y)));c.append(tuple(v[12:15]))
    p=np.array(p);c=np.array(c)
    xmin=int(p[:,0].min())-2;xmax=int(p[:,0].max())+3
    ymin=int(p[:,1].min())-2;ymax=int(p[:,1].max())+3
    tris=[(p[[0,i,i+1]],c[[0,i,i+1]]) for i in range(1,5)]
    roi=a[ymin:ymax,xmin:xmax];pred=np.full(roi.shape,64.,dtype=float)
    coverage=np.zeros(roi.shape[:2],dtype=float)
    # Integrate each affine triangle interpolant over exact clipped
    # triangles/pixel intersection; sum contributions over the fan.
    for yy in range(ymin,ymax):
        for xx in range(xmin,xmax):
            accum=np.zeros(3);area=0
            for v,col in tris:
                q=list(v)
                for ax,k,sign in [(0,xx,1),(0,xx+1,-1),(1,yy,1),(1,yy+1,-1)]:
                    q=clip(q,ax,k,sign)
                ar,cent=area_centroid(q)
                if ar<1e-6:continue
                bary=np.linalg.solve(np.array([v[:,0],v[:,1],np.ones(3)]),np.array([*cent,1]))
                accum+=ar*(bary@col);area+=ar
            if area>1e-6:
                pred[yy-ymin,xx-xmin]=accum/area;coverage[yy-ymin,xx-xmin]=area
    actual=np.any(roi!=64,axis=-1);predicted=coverage>1e-6
    both=actual&predicted;extra=~actual&predicted
    print(f'public smooth ROI actual={actual.sum()} positive-area model={predicted.sum()} both={both.sum()} missed={np.sum(actual&~predicted)} extra={extra.sum()}')
    if extra.any():print(f'extra coverage min/max={coverage[extra].min():.9f}/{coverage[extra].max():.9f}; minimum observed lit coverage {coverage[both].min():.9f}')
    for mask,label in [(both,'all both'),(both&(coverage<.999),'edge partial'),(both&(coverage>=.999),'interior')]:
        diff=abs(pred-roi)[mask]
        print(f'{label}: within2={np.sum(np.all(diff<=2,axis=-1))}/{mask.sum()} max={diff.max():.6f} MAE={diff.mean():.6f}')
    # Distinguish this research from any pass condition.
    assert extra.any() or np.any(abs(pred-roi)[both]>2)
    print('UNRESOLVED: simple positive-area/integrated RGB model does not reproduce public reference exactly; no scope 10 GPU path admitted.')
if __name__=='__main__':main()
