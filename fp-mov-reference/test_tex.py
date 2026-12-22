"""Verify TEX / TEX + MOV forms, optionally with the compiled Vulkan worker."""
import itertools
from pathlib import Path
import struct
import sys
import tempfile

from fixtures import make, words
from fp import bind, Unsupported
from replay import execute

RGBA = [bytes.fromhex(c) for c in ("c014ef31", "f281078c", "65ee3ed5", "28479904")]
BGRA = [bytes.fromhex(c) for c in ("ef14c031", "0781f28c", "3eee65d5", "99472804")]
# dual.vcg writes TEX0.yx from input.xy; the FP may swap it back.
CASES = (
    ("fetch", RGBA, "0022002211331133"),
    ("fetch_bgra", BGRA, "0022002211331133"),
    ("fetch_yx_bgra", BGRA, "0011001122332233"),
)

def check_invalid(fifo, local):
    try:
        bind(fifo, local)
    except Unsupported:
        return
    raise AssertionError("invalid texture program accepted")

def patch(data, offset, change):
    return data[:offset]+change+data[offset+len(change):]

def run(root, args):
    make(root)
    image = root/"texture.bin"
    local = image.read_bytes()
    for name, palette, indices in CASES:
        binding = root/(name+".bind")
        p = bind(binding.read_bytes(), local)
        samples = [((2*y+1)/8, (2*x+1)/8, 0, 1) for y in range(4) for x in range(4)]
        expected = b"".join(palette[int(i)] for i in indices)
        assert bytes(round(c*255) for v in samples for c in p.evaluate(v)) == expected
        coords = "yx" if name == "fetch_yx_bgra" else "xy"
        assert f"textureLod(unit0,tex0.{coords},0.0)" in p.glsl()
        assert ("target=r0;" if name == "fetch" else "target=r0.zyxw;") in p.glsl()
        if args:
            worker, cc, val = args[:3]
            rgba, _, diag = execute(root/"vp.bin", binding, image, worker=worker,
                                    compiler=cc, validator=val, cpu=len(args)==4)
            assert rgba == expected
            print(f"{name}: 16/16 Vulkan readback matches fixed golden. {diag.strip()}")

    cmd = (root/"fetch_bgra.bind").read_bytes()
    for lanes in itertools.product(range(4), repeat=4):
        x = 0x1c9c0000 | sum(v << (9+2*i) for i, v in enumerate(lanes))
        mem = patch(local, 512+16+4, struct.pack(">HH", x & 65535, x >> 16))
        p = bind(cmd, mem)
        assert "target=r0."+"".join("xyzw"[i] for i in lanes)+";" in p.glsl()
        for u, v, index in ((-1, 0, 0), (0.5, 0, 1), (0, 0.5, 2), (1, 3, 3)):
            got = p.evaluate((u, v, 0, 1))
            assert got == tuple(RGBA[index][i]/255 for i in lanes)
    # Code at 512, texture on the last row of the capture. No trailing padding.
    moved = patch(cmd, 4, words(1008))
    moved = patch(moved, 32, words(0x00100008))
    mem = patch(local, 1008, local[4:12]+local[16:24])
    assert bind(moved, mem).evaluate((0, 1, 0, 0)) == tuple(c/255 for c in BGRA[2])
    check_invalid(moved, mem[:-1])
    single = patch(cmd, 24, words(0x00010001))
    assert bind(single, local).evaluate((0.99, 0.99, 0, 0)) == tuple(c/255 for c in BGRA[0])
    for bad in (float("nan"), float("inf"), -float("inf")):
        try:
            bind(single, local).evaluate((0, bad, 0, 1))
        except Unsupported:
            continue
        raise AssertionError("non-finite sample coordinate accepted")
    check_invalid(cmd, local[:543])
    check_invalid(cmd[60:], local)
    check_invalid(cmd, patch(local, 512, local[528:544]))
    for pos, bad in ((4, 3), (4, 0xfffffffc), (8, 0x0001a529 ^ 1), (16, 0),
                     (24, 2), (24, 0x1010002), (32, 0x00100004), (32, 0x00100009),
                     (40, 0), (48, 0), (56, 0), (64, 0x202), (72, 0), (80, 0)):
        check_invalid(patch(cmd, pos, words(bad)), local)
    # Every single-bit mutation except valid swizzles and standalone TEX END.
    for i in range(32):
        for bit in (1<<j for j in range(8)):
            if (i, bit) in ((1,1),(18,2)) or (i == 20 and bit != 1) or (i,bit)==(23,1):
                continue
            check_invalid(cmd, patch(local, 512+i, bytes([local[512+i]^bit])))
    print("FP TEX: 48/48 CPU reference pixels, 256 MOV swizzles, texture bounds and invalid encodings pass")

if __name__ == "__main__":
    if len(sys.argv) not in (1, 4, 5) or len(sys.argv)==5 and sys.argv[4]!="--require-cpu":
        raise SystemExit("test_tex.py [worker compiler validator [--require-cpu]]")
    with tempfile.TemporaryDirectory() as td:
        run(Path(td), sys.argv[1:])
