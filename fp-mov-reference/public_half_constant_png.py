"""Optional pinned static1 observable check; preserve mismatch, no fitted precision."""
from collections import Counter
from fractions import Fraction
import hashlib
from pathlib import Path
import struct
import sys
from PIL import Image

def main():
    path=Path(sys.argv[1])
    assert hashlib.sha256(path.read_bytes()).hexdigest()=="7b6d05e9f08bd5de3c4a99cbec07d9e9279a50dc1ed873cf25b2ebe16de5e69b"
    img=Image.open(path);assert (img.size,img.mode)==((720,480),"RGBA")
    # Assumed normalized pixel centers across viewport; only exact half
    # values qualify. This is not a reconstruction of actual raster state.
    def eligible(n):
        return [(i,Fraction(2*i+1,2*n)) for i in range(n)
                if Fraction(struct.unpack(">e",struct.pack(">e",float(Fraction(2*i+1,2*n))))[0])==Fraction(2*i+1,2*n)]
    counts=Counter()
    for x,u in eligible(720):
        for y,vy in eligible(480):
            v=1-vy
            assert Fraction(struct.unpack(">e",struct.pack(">e",float(v)))[0])==v
            q=lambda z:int(z*255+Fraction(1,2))
            expected=(0,q(v),q(u),255);actual=img.getpixel((x,y))
            counts[max(abs(a-b) for a,b in zip(expected,actual))]+=1
    assert counts=={0:480,1:32},counts
    print("Published static1 PNG, assumed normalized centers: 480/512 exact-half eligible pixels exact RGBA8, 32/512 differ by one byte value; no console frame equivalence or fitted rounding claim.")
if __name__=="__main__":main()
