"""Optional complete original public static1 FP microcode extraction/replay."""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
from fp import decode_half_constant
from test_half_constant import draws

def check(data,digest):
    assert hashlib.sha256(data).hexdigest()==digest,"unexpected external bytes"
def main(argv):
    if len(argv) not in (1,4,5):raise SystemExit("public_half_constant.py static1.elf [worker compiler validator [--require-cpu]]")
    blob=Path(argv[0]).read_bytes()
    check(blob,"1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c")
    # ELF .data file offset=0x20520, VA=0x30520; symbols
    # _binary_fp_shader_fpo_start=0x30524 / end=0x30654.
    fpo=blob[0x20524:0x20654]
    check(fpo,"f165111b6526863508df01c673983a88de242432c6adefd1a1725777b24eedd7")
    assert struct.unpack(">8I",fpo[:32])==(0x1b5c,6,0x130,3,0x20,0xe0,0x30,0x100)
    original=fpo[0x100:0x130]
    check(original,"56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472")
    p=decode_half_constant(original)
    assert p.defined_mask==6 and p.constant_mask==9 and p.literal==(0,1,0,0)
    assert p.evaluate((.125,.375,0,1))==(0,.375,.125,1)
    # Pass all 48 original bytes untouched. This proves entire FP program
    # only in our own bounded offscreen geometry/state, not the public ELF.
    with tempfile.TemporaryDirectory() as d:
        assert draws(Path(d),argv[1:],original)==64
    check(Path(argv[0]).read_bytes(),"1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c")
    print("Original public static1 full 48-byte FP microcode SHA verified; untouched complete FP program isolated route PASS (not external ELF frame)")
if __name__=="__main__":main(sys.argv[1:])
