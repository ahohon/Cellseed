"""Independent exact-rational ideal polygon-AA model; EXPERIMENTAL, not RSX.
Uses original scope10 vertex bytes, fixed tenth-pixel reference geometry.
Integrates piecewise-affine source colors over pixel-square intersections.
No host GPU, renderer output or public expected image as model input.
"""
from fractions import Fraction as Q
from pathlib import Path
import hashlib,sys,struct
import numpy as np


def cross(a,b,c):return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])

def clip(points,axis,bound,sign):
    out=[]
    if not points:return out
    for a,b in zip(points,points[1:]+points[:1]):
        da=sign*(a[axis]-bound);db=sign*(b[axis]-bound)
        if da>=0:out.append(a)
        if (da>=0)!=(db>=0):
            t=Q(da,da-db)
            out.append((a[0]+t*(b[0]-a[0]),a[1]+t*(b[1]-a[1])))
    return out

def round_half_up(q):
    return min(255,max(0,int(q+Q(1,2))))

def geometry(verts,w,h,start=84):
    p=[];c=[]
    for i in range(start,start+6):
        v=verts[16*i:16*(i+1)];x,y,z=struct.unpack('>3f',v[:12]);assert z==-1
        px,py=w/2*(x+1),h/2*(1-y)
        assert abs(px*10-round(px*10))<.001 and abs(py*10-round(py*10))<.001
        p.append((round(px*10),round(py*10)));c.append(tuple(v[12:]))
    return p,c

def model(verts,w,h,opaque=False,start=84,mutate_last=False):
    p,c=geometry(verts,w,h,start)
    if opaque:c=[(*q[:3],255) for q in c]
    if mutate_last:c[-1]=tuple(q^255 for q in c[-1][:3])+(c[-1][3],)
    # Each dict entry is area in tenth-pixel-square units and the four
    # area-weighted affine color integrals. A whole pixel has area100.
    sums={}
    for i in range(1,5):
        tri=[p[0],p[i],p[i+1]];colors=[c[0],c[i],c[i+1]]
        area2=cross(*tri);assert area2>0
        def value(pt):
            weights=[cross(tri[1],tri[2],pt),cross(tri[2],tri[0],pt),cross(tri[0],tri[1],pt)]
            return [Q(sum(weights[k]*colors[k][j] for k in range(3)),area2) for j in range(4)]
        for yy in range(min(q[1] for q in tri)//10,(max(q[1] for q in tri)+9)//10):
            for xx in range(min(q[0] for q in tri)//10,(max(q[0] for q in tri)+9)//10):
                x,y=xx*10,yy*10
                corners=[(x,y),(x+10,y),(x+10,y+10),(x,y+10)]
                weights=[[cross(tri[k],tri[(k+1)%3],q) for q in corners] for k in range(3)]
                if any(max(ws)<=0 for ws in weights):continue
                if all(min(ws)>=0 for ws in weights):
                    # Whole square inside affine triangle: center equals exact mean.
                    area=Q(100);integral=[area*z for z in value((x+5,y+5))]
                else:
                    clipped=list(tri)
                    for axis,bound,sign in ((0,x,1),(0,x+10,-1),(1,y,1),(1,y+10,-1)):
                        clipped=clip(clipped,axis,bound,sign)
                    if len(clipped)<3:continue
                    # Independent exact integration by triangulating the
                    # clipped convex piece (not polygon centroid formula).
                    area=Q(0);integral=[Q(0) for _ in range(4)]
                    for j in range(1,len(clipped)-1):
                        sub=[clipped[0],clipped[j],clipped[j+1]]
                        ar=abs(Q(cross(*sub),2))
                        if not ar:continue
                        vals=[value(q) for q in sub];area+=ar
                        for k in range(4):integral[k]+=ar*sum(q[k] for q in vals)/3
                    if not area:continue
                key=(yy,xx)
                if key not in sums:sums[key]=[area,*integral]
                else:
                    for j,z in enumerate([area,*integral]):sums[key][j]+=z
    rgba=np.full((h,w,4),64,dtype=np.uint8);depth=np.full((h,w),0xffffff00,dtype='>u4');coverage=np.zeros((h,w),dtype=np.float64)
    partial=0;ties=0;full=0
    for (yy,xx),(area,*integral) in sums.items():
        assert 0<area<=100
        partial+=area<100;full+=area==100
        vals=[z/area for z in integral[:3]]+[integral[3]/100]
        ties+=sum((q%1)==Q(1,2) for q in vals)
        rgba[yy,xx]=[round_half_up(q) for q in vals];depth[yy,xx]=0;coverage[yy,xx]=float(area/100)
    return rgba,depth,coverage,len(sums),partial,full,ties

def main():
    if len(sys.argv)!=4:raise SystemExit('smooth_polygon_fraction_oracle.py CAPTURE_VERTS EXPECTED_PNG OUTDIR')
    verts,png,out=map(Path,sys.argv[1:]);v=verts.read_bytes();assert hashlib.sha256(v).hexdigest()=='6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9'
    assert hashlib.sha256(png.read_bytes()).hexdigest()=='95589b70b1030682a1c47f40433d0a0e4cd9d49517e59819e1e576457e5be99d'
    from PIL import Image
    ref=np.array(Image.open(png));assert ref.shape==(480,720,4) and np.all(ref[:,:,3]==255)
    out.mkdir(exist_ok=True)
    for w,h in [(1280,720),(720,480)]:
        rgba,depth,cov,n,part,full,ties=model(v,w,h)
        print(f'IDEAL MODEL {w}x{h}: lit={n}, partial={part}, full={full}, rounded half ties={ties}, RGBA SHA={hashlib.sha256(rgba.tobytes()).hexdigest()}, depth SHA={hashlib.sha256(depth.tobytes()).hexdigest()}',flush=True)
        rgba.tofile(out/f'fraction-{w}.rgba');rgba[:,:,[3,0,1,2]].tofile(out/f'fraction-{w}.argb');depth.tofile(out/f'fraction-{w}.depth')
        if w==1280:
            # Opaque witness: coverage is already exact from the same rational areas.
            # Recompute channels via model to exercise integral alpha itself.
            opaque,od,oc,*_=model(v,w,h,True);assert np.array_equal(depth,od) and np.array_equal(rgba[:,:,:3],opaque[:,:,:3]);opaque.tofile(out/'fraction-1280-opaque.rgba');opaque[:,:,[3,0,1,2]].tofile(out/'fraction-1280-opaque.argb')
            last,ld,*_=model(v,w,h,mutate_last=True);assert np.array_equal(depth,ld)
            print('sixth-vertex RGB control changed',np.count_nonzero(np.any(last!=rgba,axis=-1)),flush=True)
            print('opaque witness partial-alpha count',np.count_nonzero((oc>0)&(opaque[:,:,3]>0)&(opaque[:,:,3]<255)), 'alpha byte zero at covered',np.count_nonzero((oc>0)&(opaque[:,:,3]==0)), 'SHA',hashlib.sha256(opaque.tobytes()).hexdigest(),flush=True)
        else:
            ys,xs=np.where(cov>0);roi=(slice(ys.min()-2,ys.max()+3),slice(xs.min()-2,xs.max()+3))
            r=ref[roi][:,:,:3];a=rgba[roi][:,:,:3];m=cov[roi]>0;expected=np.any(r!=64,axis=-1);both=m&expected
            print(f'public ROI ideal={m.sum()} expected={expected.sum()} extra={(m&~expected).sum()} missed={(expected&~m).sum()} exact rounded RGB={np.count_nonzero(np.all(a[both]==r[both],axis=-1))}/{both.sum()}; alpha provenance not observed',flush=True)
    print('Independent IDEAL coverage model only, not a physical RSX oracle; scope10 exact path remains refusing.')
if __name__=='__main__':main()
