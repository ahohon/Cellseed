"""Produce bounded guest VP upload, fragment bindings and one immutable local-memory capture."""
from pathlib import Path
from struct import pack
import sys
HERE=Path(__file__).resolve().parent
NAMES=("identity","swapped","repeat","tex_xyxy","tex_wzyx")
def raw(name):
    return bytes.fromhex((HERE/(name+".hex")).read_text())
def words(*u):return pack(">"+str(len(u))+"I",*u)

# Hand-encoded unit-zero instructions following PSL1GHT rsx_fp_ucode.h.
# Separate from the binary-compiler oracle for the original MOV programs.
TEX = bytes.fromhex("9e00 1700 8801 1c9c c800 0001 c800 3fe1")
MOV_BGRA = bytes.fromhex("1e01 0100 8c00 1c9d c800 0001 c800 0001")

def texture_captures(root):
    # Independent local image, same addressable snapshot for code and ARGB8.
    memory = bytearray([0xcd])*1024
    memory[4:24] = bytes.fromhex("31c014ef 8cf28107 deadbeef d565ee3e 04284799")
    state = words(0x00081a00, 4, 0x0001a529, 0x00041a10, 0xaae4,
                  0x00041a18, 0x00020002, 0x00041840, 0x0010000c, 0x00041a0c,
                  0x80000000, 0x00041a14, 0x01012000, 0x00041a08, 0x00030303)
    last = bytes.fromhex("9e01") + TEX[2:]
    transpose = TEX[:4] + bytes.fromhex("2201") + TEX[6:]
    for pc, name, data in ((256, "fetch", last), (512, "fetch_bgra", TEX+MOV_BGRA),
                           (768, "fetch_yx_bgra", transpose+MOV_BGRA)):
        memory[pc:pc+len(data)] = data
        command = words(0x000408e4, pc+1, 0x00040b40, 1, 0x00041d60, 0x02000440)
        (root/(name+".bind")).write_bytes(state+command)
    (root/"texture.bin").write_bytes(memory)

def swizzle_operand(lanes):
    return sum(lane << (9+2*i) for i, lane in enumerate(lanes))


def inst_words(*values):
    # RSX instruction words have their two 16-bit halves exchanged, not bytes.
    return b"".join(pack(">HH", w & 65535, w >> 16) for w in values)


def mul(lhs, rhs):
    # Test fixture generator, not used by the translator. Canonical full R0
    # operands, END, condition true; two independent lane selections.
    return inst_words(0x02001e01, 0x1c9c0000 | swizzle_operand(lhs),
                      swizzle_operand(rhs), 0x0001c800)


def arithmetic_captures(root):
    ident = (0, 1, 2, 3)
    code = bytearray([0xcd])*1280
    # Keep the original compiler output exactly unchanged.
    code[256:288] = raw("contrast")
    # Other variants are hand-encoded based on the pinned public format.
    mov_col = inst_words(0x01003e00, 0x1c9c0001 | swizzle_operand((3,0,1,0)),
                         0x0001c800, 0x3fe1c800)
    code[512:544] = mov_col + mul(ident, (3,2,1,0))
    mov_tex = inst_words(0x01009e00, 0x1c9c0001 | swizzle_operand((0,1,0,1)),
                         0x0001c800, 0x3fe1c800)
    code[768:800] = mov_tex + mul(ident, (1,1,3,0))
    # Genuine compiler partial .xy MOV: unused .zw must remain undefined.
    code[1024:1056] = raw("tex2_mul")
    (root/"arithmetic.bin").write_bytes(code)
    for pc, name, coord in ((256, "square", ()), (512, "product", ()),
                            (768, "tex_product", (0x00040b40,1)),
                            (1024, "tex2_mul", (0x00040b40,1))):
        (root/(name+".bind")).write_bytes(words(0x000408e4,pc+1,*coord,0x00041d60,0x02000440))
    # Preserve the bounded texture state, bytes and row padding from 0.22;
    # alter only the shader instructions selected by the guest FP address.
    texture = bytearray((root/"texture.bin").read_bytes())
    texture[512:544] = TEX + mul(ident, (3,2,1,0))
    texture[768:800] = TEX[:4] + bytes.fromhex("2201") + TEX[6:] + mul((2,0,3,1), (3,1,0,2))
    (root/"texture-arithmetic.bin").write_bytes(texture)
    (root/"fetch_product.bind").write_bytes((root/"fetch_bgra.bind").read_bytes())
    (root/"fetch_yx_product.bind").write_bytes((root/"fetch_yx_bgra.bind").read_bytes())


def add(lhs, rhs):
    return inst_words(0x03001e01,0x1c9c0000 | swizzle_operand(lhs),
                      swizzle_operand(rhs),0x0001c800)


def addition_captures(root):
    # Genuine compiler bytes, including one partial input MOV. Distinct from
    # the hand-encoded texture path below.
    data=bytearray([0xcd])*768
    data[256:288]=raw("sum_input")
    data[512:544]=raw("sum_partial")
    (root/"sum-input.bin").write_bytes(data)
    (root/"sum_input.bind").write_bytes(words(0x000408e4,257,0x00041d60,0x02000440))
    (root/"sum_partial.bind").write_bytes(words(0x000408e4,513,0x00040b40,1,0x00041d60,0x02000440))
    memory=bytearray((root/"texture.bin").read_bytes())
    # Independent low-range palette to keep all true sums normalized.
    # Row padding (deadbeef) remains unchanged.
    memory[4:12]=bytes.fromhex("37141028 5a641807")
    memory[16:24]=bytes.fromhex("2f112663 03716937")
    memory[512:544]=TEX+add((0,1,2,3),(3,2,1,0))
    memory[768:800]=TEX[:4]+bytes.fromhex("2201")+TEX[6:]+add((2,0,3,1),(3,1,0,2))
    (root/"sum-texture.bin").write_bytes(memory)
    (root/"fetch_sum.bind").write_bytes((root/"fetch_bgra.bind").read_bytes())
    (root/"fetch_yx_sum.bind").write_bytes((root/"fetch_yx_bgra.bind").read_bytes())


def make(root):
    root.mkdir(exist_ok=True,parents=True)
    texture_captures(root)
    arithmetic_captures(root)
    addition_captures(root)
    for shader,out in (("dual","vp.bin"),("dual_alt","vp-alt.bin")):
        vp=raw(shader)
        (root/out).write_bytes(words(0x00081e9c,0,0,(len(vp)//4)<<18|0x0b80)+vp)
    local=bytearray([0xcd])*1536
    for i,name in enumerate(NAMES):
        off=256*(i+1);data=raw(name);local[off:off+16]=data
        coord=(0x00040b40,1 if name=="tex_xyxy" else 0) if name.startswith("tex_") else ()
        (root/(name+".bind")).write_bytes(words(0x000408e4,off+1,*coord,0x00041d60,0x02000440))
    (root/"local.bin").write_bytes(local)
if __name__=="__main__":make(Path(sys.argv[1]))
