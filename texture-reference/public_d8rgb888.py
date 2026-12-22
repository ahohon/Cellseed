"""Optional pinned public texture_formats D8RGB888 observable flat-footprint oracle.
No fixture download or execution; pass two separately acquired PNG files.
"""
import argparse
from collections import Counter
import hashlib
from pathlib import Path
from PIL import Image

def pinned(path,wanted,shape):
    assert hashlib.sha256(path.read_bytes()).hexdigest()==wanted, "unexpected PNG bytes"
    img=Image.open(path)
    assert (img.size,img.mode)==(shape,"RGBA")
    return img
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original",type=Path);parser.add_argument("expected",type=Path)
    opt=parser.parse_args()
    src=pinned(opt.original,"bbfebad1094947f028415b410dc90035023318b93db443d3b9bde09a9f2fc74e",(256,256))
    dst=pinned(opt.expected,"2ddab3711fcb3dfc1a46c13a90b2cdcfecae307e13769e9655906623c04dcc89",(720,480))
    counts=Counter()
    for y in range(96):
        for x in range(144):
            # Tile 2 on the first row, from public layout. Flat 3x3 source
            # quantization footprints only; no claim about filtration or edges.
            sx=(2*x+1)*256//288;sy=(2*y+1)*256//192
            q={src.getpixel((i,j))[:3]
               for i in range(max(0,sx-1),min(256,sx+2))
               for j in range(max(0,sy-1),min(256,sy+2))}
            if len(q)!=1:continue
            rgb=q.pop()
            out=dst.getpixel((144+x,y))
            counts[(out[:3]==rgb,out[3]==255)]+=1
    assert counts=={(True,True):3902},counts
    print("Published D8RGB888 tile: 3902/3902 flat 3x3 source RGB footprints exact direct RGB; PNG alpha opaque (not a raw-alpha oracle). Excludes 9922 non-flat footprint pixels.")
if __name__=="__main__":main()
