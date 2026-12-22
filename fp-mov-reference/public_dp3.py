"""Optional actual pinned public shader DP3 extraction and isolated replay."""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
from fp import decode_dp3_instruction
from test_dp3 import gpu_draws

def check(data,digest):
    assert hashlib.sha256(data).hexdigest()==digest,"unexpected external bytes"
def main(argv):
    if len(argv) not in (1,4,5):raise SystemExit("public_dp3.py static4.elf [worker compiler validator [--require-cpu]]")
    blob=Path(argv[0]).read_bytes()
    check(blob,"cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7")
    # ELF .data file offset=0x20520, VA=0x30520; symbols
    # _binary_fp_shader_fpo_start=0x30524 / end=0x369b4.
    fpo=blob[0x20524:0x269b4]
    check(fpo,"e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd")
    assert struct.unpack(">8I",fpo[:32])==(0x1b5c,6,0x6490,4,0x20,0x140,0x6330,0x160)
    ucode=fpo[0x160:0x6490]
    check(ucode,"3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee")
    original=ucode[0x150:0x160]
    check(original,"acce10ce048acc595066a5bf3f95e8205d9b7914f32f8c4fed21b84ae20a36cf")
    op=decode_dp3_instruction(original,end=False)
    assert op.lhs==op.rhs==(0,1,2,3) and op.write_mask==1
    assert op.execute((.125,.25,.5,1))==(.328125,.25,.5,1)
    # Original instruction decoded untouched. Isolated replay below adds only
    # terminal bit, with our own MOV/VP/host render state (not external frame).
    with tempfile.TemporaryDirectory() as d:
        assert gpu_draws(Path(d),argv[1:],original)==80
    check(Path(argv[0]).read_bytes(),"cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7")
    print("Original public static4 DP3 instruction SHA verified; exact unchanged decode, END-only isolated route passed (not whole original shader)")
if __name__=="__main__":main(sys.argv[1:])
