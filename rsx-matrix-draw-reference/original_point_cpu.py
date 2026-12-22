"""Actual published first POINTS private CPU vs isolated Vulkan oracle."""
from pathlib import Path
import hashlib,sys,tempfile,struct
import numpy as np
from point_probe import call,build,bind,words
def main():
    lines=len(sys.argv)>1 and sys.argv[1]=='--lines'
    strip=len(sys.argv)>1 and sys.argv[1]=='--strip'
    loop=len(sys.argv)>1 and sys.argv[1]=='--loop'
    tri_strip=len(sys.argv)>1 and sys.argv[1]=='--tri-strip'
    tri_fan=len(sys.argv)>1 and sys.argv[1]=='--tri-fan'
    quad_strip=len(sys.argv)>1 and sys.argv[1]=='--quad-strip'
    quads=len(sys.argv)>1 and sys.argv[1]=='--quads'
    poly_points=len(sys.argv)>1 and sys.argv[1]=='--poly-points'
    poly_line=len(sys.argv)>1 and sys.argv[1]=='--poly-line'
    poly_stipple=len(sys.argv)>1 and sys.argv[1]=='--poly-stipple'
    poly_fill=(len(sys.argv)>1 and sys.argv[1]=='--poly-fill') or poly_points or poly_line or poly_stipple
    tris=(len(sys.argv)>1 and sys.argv[1]=='--tris') or tri_strip or tri_fan or quad_strip or quads
    if lines or strip or loop or tris or poly_fill:del sys.argv[1]
    if len(sys.argv)!=8:raise SystemExit('original_point_cpu.py CPU_WORKER GPU_WORKER GLSLANG SPIRV_VAL FIFO FP VERTICES')
    cpu,gpu,cc,val=map(Path,sys.argv[1:5]);fifo,fp,verts=map(Path,sys.argv[5:8])
    fs=(fifo.read_bytes(),fp.read_bytes(),verts.read_bytes())
    for blob,n,h in zip(fs,(1364,16,1728),('f431c880e8963404dfcc165a90bec2a6b9d51288e688807ae2d423d4b5de3775','332e64acaca1cdfaf54347e7abb19897fbf94c471282657eb5fd37d935acea31','6ecd4d85fb8ae9b346bff4d39d3a4b9ec49545f71ac93b73d0ec550fc4610dd9')):
        assert len(blob)==n and hashlib.sha256(blob).hexdigest()==h
    with tempfile.TemporaryDirectory() as td:
        root=Path(td);c,z=root/'color.argb',root/'depth.z24s8'
        result,_=call([cpu,fifo,fp,verts,c,z]+(['poly-stipple'] if poly_stipple else ['poly-line'] if poly_line else ['poly-points'] if poly_points else ['poly-fill'] if poly_fill else ['quads'] if quads else ['quad-strip'] if quad_strip else ['tri-fan'] if tri_fan else ['tri-strip'] if tri_strip else ['tris'] if tris else ['loop'] if loop else ['strip'] if strip else ['lines'] if lines else []));print(result.decode().strip())
        argb=np.frombuffer(c.read_bytes(),dtype=np.uint8).reshape((720,1280,4))
        rgba=argb[:,:,[1,2,3,0]]
        depth=np.frombuffer(z.read_bytes(),dtype='>u4').reshape((720,1280))
        expected=np.full(rgba.shape,64,dtype=np.uint8)
        expected_z=np.full(depth.shape,0xffffff00,dtype=np.uint32)
        # Exact llvmpipe top/left point-edge rule, deduced from known
        # independent Vulkan probe and actual source centers; not PS3 claim.
        if poly_stipple:
            positions=[];colors=[]
            for i in range(102,108):
                v=fs[2][16*i:16*(i+1)]
                ax,ay,z0=struct.unpack('>3f',v[:12]);assert z0==-1
                px,py=640*(ax+1),360*(1-ay)
                assert abs(10*px-round(10*px))<.001 and abs(10*py-round(10*py))<.001
                positions.append((px,py));colors.append(tuple(v[12:]))
            p0=np.array(positions);c0=np.array(colors)
            # Independently decode the actual 32-row FIFO packet.
            assert struct.unpack_from('>I',fs[0],0x498)[0]==0x00801480
            pattern=struct.unpack_from('>32I',fs[0],0x49c)
            assert pattern==tuple(1<<row for row in range(32))
            rows=np.array(pattern,dtype=np.uint32)
            x,y=np.meshgrid(np.arange(1280,dtype=np.uint32),np.arange(720,dtype=np.uint32))
            fx,fy=x+.5,y+.5
            mask=((rows[y&31]>>((x&31)^24))&1).astype(bool)
            unswapped=((rows[y&31]>>(x&31))&1).astype(bool)
            colliding=((rows[(y&31)^24]>>(x&31))&1).astype(bool)
            # This observed diagonal pattern cannot distinguish byte-lane
            # column reversal from a row-XOR permutation. Do not generalize.
            assert np.array_equal(mask,colliding)
            def polygon(colors,mask):
                image=np.full(rgba.shape,64,dtype=np.uint8);covered=np.zeros((720,1280),dtype=bool)
                counts=[]
                for i in range(1,5):
                    tri=(0,i,i+1);v=p0[list(tri)];mc=colors[list(tri)]
                    inv=np.linalg.inv(np.array([v[:,0],v[:,1],np.ones(3)]))
                    bary=np.stack([inv[j,0]*fx+inv[j,1]*fy+inv[j,2] for j in range(3)],axis=-1)
                    hit=np.all(bary>1e-10,axis=-1)&mask
                    assert not np.any(hit&covered)
                    real=np.clip(np.floor(bary@mc+.5),0,255).astype(np.uint8)
                    image[hit]=real[hit];covered|=hit;counts.append(int(hit.sum()))
                return image,covered,counts
            expected,covered,counts=polygon(c0,mask)
            assert counts==[164,231,323,64]
            expected_z[covered]=0
            mutated=c0.copy();mutated[-1,:3]^=255
            alt,m,_=polygon(mutated,mask)
            assert np.array_equal(m,covered) and np.count_nonzero(np.any(alt!=expected,axis=-1))==64
            alt,m,_=polygon(c0,unswapped)
            assert m.sum()==783 and np.count_nonzero(m^covered)==1565 and np.count_nonzero(np.any(alt!=expected,axis=-1))==1565
            print(f'independent captured mask: 782 lit {counts}, sixth RGB control 64 changed; unswapped 1565 RGBA/coverage differences; row-XOR collision confirms general pattern mapping unresolved')
        elif poly_line:
            positions=[];colors=[]
            for i in range(96,102):
                v=fs[2][16*i:16*(i+1)]
                ax,ay,z0=struct.unpack('>3f',v[:12]);assert z0==-1
                px,py=640*(ax+1),360*(1-ay)
                assert abs(10*px-round(10*px))<.001 and abs(10*py-round(10*py))<.001
                positions.append((round(px,1),round(py,1)));colors.append(tuple(v[12:]))
            p0=np.array(positions);c0=np.array(colors)
            x,y=np.meshgrid(np.arange(1280)+.5,np.arange(720)+.5)
            def perimeter(colors,top=True):
                image=np.full(rgba.shape,64,dtype=np.uint8);covered=np.zeros((720,1280),dtype=bool)
                counts=[]
                for i in range(6):
                    j=(i+1)%6;u=p0[j]-p0[i];length=np.linalg.norm(u)
                    dx,dy=x-p0[i,0],y-p0[i,1]
                    along=(dx*u[0]+dy*u[1])/length
                    perpendicular=(dx*u[1]-dy*u[0])/length
                    m=(along>=0)&(along<length)
                    if u[1]==0:m&=(dy>=-.5)&(dy<.5) if top else (dy>-.5)&(dy<=.5)
                    else:m&=abs(perpendicular)<.5
                    assert not np.any(m&covered)
                    real=colors[i]+(along/length)[:,:,None]*(colors[j]-colors[i])
                    image[m]=np.clip(np.floor(real[m]+.5),0,255).astype(np.uint8)
                    covered|=m;counts.append(int(m.sum()))
                return image,covered,counts
            expected,covered,counts=perimeter(c0)
            assert counts==[192,68,68,192,68,68]
            expected_z[covered]=0
            mutated=c0.copy();mutated[-1,:3]^=255
            alt,m,_=perimeter(mutated)
            assert np.array_equal(m,covered) and np.count_nonzero(np.any(alt!=expected,axis=-1))==136
            alternate,m,_=perimeter(c0,False)
            assert m.sum()==covered.sum()==656 and np.count_nonzero(np.any(alternate!=expected,axis=-1))==768
            print(f'independent BACK LINE six-edge perimeter {counts}, sixth RGB control 136 changed; bottom-row tie has 768 RGBA mismatches despite equal coverage count')
        elif poly_points:
            candidate=np.zeros((720,1280),dtype=bool)
            other=np.full(rgba.shape,64,dtype=np.uint8)
            x,y=np.meshgrid(np.arange(1280)+.5,np.arange(720)+.5)
            for i in range(90,96):
                v=fs[2][16*i:16*(i+1)]
                ax,ay,z0=struct.unpack('>3f',v[:12]);assert z0==-1
                px,py=640*(ax+1),360*(1-ay)
                assert abs(10*px-round(10*px))<.001 and abs(10*py-round(10*py))<.001
                px,py=round(px,1),round(py,1)
                # Independent geometric width-one square with measured
                # left/top-inclusive sample rule at integer centers.
                m=(x>=px-.5)&(x<px+.5)&(y>=py-.5)&(y<py+.5)
                assert m.sum()==1 and not np.any(candidate&m)
                expected[m]=tuple(v[12:]);expected_z[m]=0;candidate|=m
                other[int(np.floor(py)),int(np.floor(px))]=tuple(v[12:])
            assert candidate.sum()==6 and np.count_nonzero(np.any(other!=expected,axis=-1))==12
            print('independent BACK POINT: six exact width-one samples; opposite integer ties produce 12 mismatches')
        elif poly_fill:
            positions=[];colors=[]
            for i in range(78,84):
                v=fs[2][16*i:16*(i+1)]
                x,y,z0=struct.unpack('>3f',v[:12]);assert z0==-1
                px,py=640*(x+1),360*(1-y)
                assert abs(10*px-round(10*px))<.001 and abs(10*py-round(10*py))<.001
                positions.append((px,py));colors.append(tuple(v[12:]))
            p0=np.array(positions);c0=np.array(colors)
            x,y=np.meshgrid(np.arange(1280)+.5,np.arange(720)+.5)
            def polygon(p,colors,pivot):
                image=np.full(rgba.shape,64,dtype=np.uint8);covered=np.zeros((720,1280),dtype=bool)
                counts=[]
                for i in range(1,5):
                    tri=(pivot,(pivot+i)%6,(pivot+i+1)%6)
                    v=p[list(tri)];mc=colors[list(tri)]
                    inv=np.linalg.inv(np.array([v[:,0],v[:,1],np.ones(3)]))
                    bary=np.stack([inv[j,0]*x+inv[j,1]*y+inv[j,2] for j in range(3)],axis=-1)
                    geometric=np.all(bary>1e-10,axis=-1)
                    assert not np.any(geometric&covered)
                    real=np.clip(np.floor(bary@mc+.5),0,255).astype(np.uint8)
                    image[geometric]=real[geometric];covered|=geometric;counts.append(int(geometric.sum()))
                return image,covered,counts
            # Independent raw, unrounded guest screen-coordinate model.
            # This differs from the C++ tenth-grid integer arithmetic.
            expected,covered,counts=polygon(p0,c0,0)
            assert counts==[5184,7256,10368,2072]
            expected_z[covered]=0
            mutated=c0.copy();mutated[-1,:3]^=255
            alt,m,_=polygon(p0,mutated,0)
            assert np.array_equal(m,covered) and np.count_nonzero(np.any(alt!=expected,axis=-1))==2072
            # Independent alternatives: all pivots cover the same region,
            # but different interpolation. Even snapping interpolation
            # as well as coverage to the 8-bit grid is demonstrably wrong.
            differences=[]
            for pivot in range(1,6):
                alt,m,_=polygon(p0,c0,pivot)
                assert np.array_equal(m,covered)
                differences.append(int(np.count_nonzero(np.any(alt!=expected,axis=-1))))
            assert differences==[24863,19661,24821,22788,24836]
            snapped,m,_=polygon(np.round(p0*256)/256,c0,0)
            assert np.array_equal(m,covered) and np.count_nonzero(np.any(snapped!=expected,axis=-1))==13
            print(f'independent hexagon raw float: six source vertices, four triangles {counts}, sixth RGB control 2072 changed; alternate pivots {differences}, snapped interpolant 13 mismatches')
        elif tris:
            # Independent floating barycentric inverse from original
            # vertex bytes. No CPU edge equations or sample input.
            positions=[];colors=[]
            for i in range(48,56) if quads else range(40,48) if quad_strip else range(32,40) if tri_fan else range(24,32) if tri_strip else range(16,24):
                v=fs[2][16*i:16*(i+1)]
                x,y,z0=struct.unpack('>3f',v[:12]);assert z0==-1
                px,py=640*(x+1),360*(1-y)
                assert abs(px-round(px))<.001 and abs(py-round(py))<.001
                positions.append((round(px),round(py)));colors.append(tuple(v[12:]))
            p0=np.array(positions);c0=np.array(colors)
            x,y=np.meshgrid(np.arange(1280)+.5,np.arange(720)+.5)
            covered=np.zeros((720,1280),dtype=bool)
            triangles=[t for i in range(0,8,4) for t in ((i,i+1,i+2),(i,i+2,i+3))] if quads else [t for i in range(0,6,2) for t in ((i,i+1,i+2),(i+1,i+3,i+2))] if quad_strip else [(0,i,i+1) for i in range(1,7)] if tri_fan else [(i,i+1,i+2) for i in range(6)] if tri_strip else [(0,1,2),(3,4,5)]
            conflicting_overlaps=0;last_change=0;all_samples=0;degenerate=0
            mutated=c0.copy();mutated[-1,:3]^=255
            for i,tri in enumerate(triangles):
                v=p0[list(tri)];mc=c0[list(tri)]
                matrix=np.array([v[:,0],v[:,1],np.ones(3)])
                if abs(np.linalg.det(matrix))<1e-8:
                    assert tri_fan and i==3;degenerate+=1;continue
                inv=np.linalg.inv(matrix)
                bary=np.stack([inv[j,0]*x+inv[j,1]*y+inv[j,2] for j in range(3)],axis=-1)
                geometric=np.all(bary>0,axis=-1)
                assert geometric.sum()==([6912,6912,10368,0,17280,6912][i] if tri_fan else 6912)
                all_samples+=np.count_nonzero(geometric)
                m=geometric&~covered
                real=np.clip(np.floor(bary@mc+.5),0,255).astype(np.uint8)
                expected_count=[6912,3456,6912,3456][i] if quads else [6912,3456,6912,0,9504,1976][i] if tri_fan else 2304 if (tri_strip or quad_strip) and i in (2,4) else 6912
                assert m.sum()==expected_count
                conflicting_overlaps+=np.count_nonzero(geometric&covered&np.any(real!=expected,axis=-1))
                if tri_strip or tri_fan or quad_strip or quads:
                    altered=np.clip(np.floor(bary@mutated[list(tri)]+.5),0,255).astype(np.uint8)
                    last_change+=np.count_nonzero(m&np.any(real!=altered,axis=-1))
                expected[m]=real[m];covered|=m
            if quads:
                assert all_samples==27648 and conflicting_overlaps==6912 and last_change==3456
                assert all_samples-covered.sum()==6912
                print('independent quads: 27648 geometric samples, 6912 conflicting equal-depth overlaps suppressed, last-vertex RGB control predicts 3456 changed pixels')
                # Self-crossing quad perimeters: test both the other
                # diagonal and the chosen diagonal's reversed order.
                for reverse in (False,True):
                    alt=np.full(rgba.shape,64,dtype=np.uint8)
                    alt_covered=np.zeros((720,1280),dtype=bool)
                    for i in (0,4):
                        other=((i,i+2,i+3),(i,i+1,i+2)) if reverse else ((i,i+1,i+3),(i+1,i+2,i+3))
                        for tri in other:
                            v=p0[list(tri)];mc=c0[list(tri)]
                            inv=np.linalg.inv(np.array([v[:,0],v[:,1],np.ones(3)]))
                            bary=np.stack([inv[j,0]*x+inv[j,1]*y+inv[j,2] for j in range(3)],axis=-1)
                            m=np.all(bary>0,axis=-1)&~alt_covered
                            real=np.clip(np.floor(bary@mc+.5),0,255).astype(np.uint8)
                            alt[m]=real[m];alt_covered|=m
                    assert np.count_nonzero(np.any(alt!=expected,axis=-1))==(6912 if reverse else 27648)
                    assert np.count_nonzero(alt_covered^covered)==(0 if reverse else 13824)
                print('alternative diagonal: 27648 RGBA mismatches, 13824 coverage differences; reversed order: 6912 RGBA mismatches, identical coverage')
            elif tri_fan:
                assert degenerate==1 and all_samples==48384 and conflicting_overlaps==19612 and last_change==1976
                assert all_samples-covered.sum()==19624
                print('independent fan order: one degenerate triangle, 48384 geometric samples, 19624 equal-depth overlaps suppressed (19612 conflicting), eighth-vertex RGB control predicts 1976 changed pixels')
            elif tri_strip or quad_strip:
                assert conflicting_overlaps==9216 and last_change==6891 and all_samples-covered.sum()==9216
                print('independent strip order: 41472 geometric samples, 9216 conflicting equal-depth overlaps suppressed, last-vertex RGB control predicts 6891 changed pixels')
                if quad_strip:
                    # Independent alternative diagonal control: construct
                    # the other perimeter split, same ordered quads.
                    alternate=np.full(rgba.shape,64,dtype=np.uint8)
                    alt_covered=np.zeros((720,1280),dtype=bool)
                    for i in range(0,6,2):
                        for tri in ((i,i+1,i+3),(i,i+3,i+2)):
                            v=p0[list(tri)];mc=c0[list(tri)]
                            inv=np.linalg.inv(np.array([v[:,0],v[:,1],np.ones(3)]))
                            bary=np.stack([inv[j,0]*x+inv[j,1]*y+inv[j,2] for j in range(3)],axis=-1)
                            m=np.all(bary>0,axis=-1)&~alt_covered
                            real=np.clip(np.floor(bary@mc+.5),0,255).astype(np.uint8)
                            alternate[m]=real[m];alt_covered|=m
                    assert np.count_nonzero(np.any(alternate!=expected,axis=-1))==32237
                    assert np.array_equal(alt_covered,covered)
                    print('alternative diagonal produces 32237 different RGBA pixels despite equal unique coverage')
            else:assert conflicting_overlaps==0
            expected_z[covered]=0
        elif loop:
            # Independent floating projection of axis-extended width-one
            # AA rectangles: same observed host model, no CPU sample input.
            positions=[];colors=[]
            for i in range(12,16):
                v=fs[2][16*i:16*(i+1)]
                x,y,z0=struct.unpack('>3f',v[:12]);assert z0==-1 and v[15]==0
                px,py=640*(x+1),360*(1-y)
                assert abs(px-round(px))<.001 and abs(py-round(py))<.001
                positions.append((round(px),round(py)));colors.append(tuple(v[12:]))
            p0=np.array(positions);c0=np.array(colors)
            x,y=np.meshgrid(np.arange(1280)+.5,np.arange(720)+.5)
            covered=np.zeros((720,1280),dtype=bool)
            for i in range(4):
                j=(i+1)%4;u=p0[j]-p0[i];length=np.linalg.norm(u)
                dx,dy=x-p0[i,0],y-p0[i,1]
                along=(dx*u[0]+dy*u[1])/length
                perpendicular=(dx*u[1]-dy*u[0])/length
                m=(along>=-.5)&(along<length+.5)&(abs(perpendicular)<1)
                m&=~covered
                real=c0[i]+((along+.5)/(length+1))[:,:,None]*(c0[j]-c0[i])
                expected[m]=np.floor(real[m]+.5).astype(np.uint8);covered|=m
            expected_z[covered]=0
        elif strip:
            # Independent floating analytic projection and perpendicular
            # distance (not the CPU fixed-integer sample algorithm).
            positions=[];colors=[]
            for i in range(8,12):
                v=fs[2][16*i:16*(i+1)]
                x,y,z0=struct.unpack('>3f',v[:12]);assert z0==-1
                px,py=640*(x+1),360*(1-y)
                assert abs(px-round(px))<.001 and abs(py-round(py))<.001
                positions.append((round(px),round(py)));colors.append(tuple(v[12:]))
            p0=np.array(positions);c0=np.array(colors)
            x,y=np.meshgrid(np.arange(1280)+.5,np.arange(720)+.5)
            covered=np.zeros((720,1280),dtype=bool)
            for i in range(3):
                j=i+1;u=p0[j]-p0[i];length=np.linalg.norm(u)
                dx,dy=x-p0[i,0],y-p0[i,1]
                along=(dx*u[0]+dy*u[1])/length
                perpendicular=(dx*u[1]-dy*u[0])/length
                if u[1]==0:m=(along>=0)&(along<length)&(perpendicular<=2.5)&(perpendicular>-2.5)
                else:m=(along>=0)&(along<length)&(abs(perpendicular)<2.5)
                m&=~covered
                real=c0[i]+(along/length)[:,:,None]*(c0[j]-c0[i])
                expected[m]=np.floor(real[m]+.5).astype(np.uint8);covered|=m
            expected_z[covered]=0
        elif lines:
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
        args=[gpu]+(['scope','13'] if poly_stipple else ['scope','12'] if poly_line else ['scope','11'] if poly_points else ['scope','9'] if poly_fill else ['scope','8'] if quads else ['scope','7'] if quad_strip else ['scope','6'] if tri_fan else ['scope','5'] if tri_strip else ['scope','4'] if tris else ['scope','3'] if loop else ['scope','2'] if strip else ['scope','1'] if lines else [])
        shader,_=call(args+['vertex',fifo,fp,verts]);vs=build(shader.decode('ascii'),'vert',root,cc,val)
        p=bind(words(0x000408e4,1,0x00041d60,0x02000440),fs[1])
        fragment=p.glsl()
        if poly_stipple:
            raw,_=call(args+['stipple',fifo,fp,verts]);decoded=tuple(map(int,raw.split()));assert decoded==pattern
            marker='void main(){';assert fragment.count(marker)==1
            fragment=fragment.replace(marker,'const uint rows[32]=uint[32]('+','.join(str(v)+'u' for v in decoded)+');\n'+marker+'if(((rows[uint(gl_FragCoord.y)&31u]>>((uint(gl_FragCoord.x)&31u)^24u))&1u)==0u) discard;')
        frag=build(fragment,'frag',root,cc,val);out=root/'gpu.rgba'
        _,diag=call(args+['render',fifo,fp,verts,vs,frag,out]);print(diag.strip())
        raw=out.read_bytes();assert hashlib.sha256(raw).hexdigest()==('360ca052bc9d5d97a94d138e44d55ecdc5690237cd2aefe14a092c1298e97f21' if poly_stipple else 'c2e93314366ff453a87f7668ff11da51607912abe7223f8b1154430a6dd02079' if poly_line else 'f2a5133e3ef3f3cf1725f5a84fbda2b413765b24cce0c35a043fa5f4d0c53abf' if poly_points else '82690a5c32ad7277c512588be44fa86a6dc69b99cb1889707515da2538be28dc' if poly_fill else '01170365e1cfa26b38584e8906d5342cb3b85afc330b72c04d2a5fc992c4210f' if quads else '77aa7c6deed50c04a625347808e29324b49369edf0fddc611cbe91c60d8d73d5' if quad_strip else '99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34' if tri_fan else '336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b' if tri_strip else '0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4' if tris else 'f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1' if loop else 'bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401' if strip else '36cfb2cdb7e65e385488549ea06a68864ef116dd7f37415b3e6e638697609454' if lines else '375f4f92efbba622df8d1370489ce4cc16674a979cafed6e9ff13923bef3e1e7')
        actual=np.frombuffer(raw,dtype=np.uint8).reshape((720,1280,4))
        assert np.array_equal(actual,rgba)
        count=int(np.count_nonzero(expected_z==0));assert count==(782 if poly_stipple else 656 if poly_line else 6 if poly_points else 24880 if poly_fill else 20736 if quads else 28760 if tri_fan else 32256 if (tri_strip or quad_strip) else 13824 if tris else 1174 if loop else 2085 if strip else 84 if lines else 100)
        print(f'original {"BACK FILL STIPPLE POLYGON" if poly_stipple else "BACK LINE POLYGON" if poly_line else "BACK POINT POLYGON" if poly_points else "BACK FILL POLYGON" if poly_fill else "QUADS" if quads else "QUAD_STRIP" if quad_strip else "TRIANGLE_FAN" if tri_fan else "TRIANGLE_STRIP" if tri_strip else "TRIANGLES" if tris else "smooth LINE_LOOP" if loop else "wide LINE_STRIP" if strip else "stippled LINES" if lines else "first POINTS"} CPU/Vulkan exact RGBA {1280*720}/{1280*720}; CPU Z24S8 exact same pixel count; {count} lit/depth writes, {1280*720-count} clear. ARGB SHA {hashlib.sha256(c.read_bytes()).hexdigest()} depth SHA {hashlib.sha256(z.read_bytes()).hexdigest()}')
if __name__=='__main__':main()
