#!/usr/bin/env python3
"""Build a test-only guest from pinned PSL1GHT code; rational reference, no SDK/host APIs."""
import argparse
import hashlib
from fractions import Fraction
from pathlib import Path
import random
import subprocess
import tempfile
import os

SOURCE_SHA = '0b0ae4bc0ad110469f9ce41269a7de69f5d1a8d455933490abdd7e2f38b3be68'
ELF_SHA = '31f4027117b4596bb3f71c4945d0ba5080dc3714cc0c342808e36e08bf8619dd'
REFERENCE_SHA = '9fa7136680f48a73cba4912b6ae78b5fa5bd82bceba215bd35b4ade2454b9aaa'
SOURCE_URL = ('https://raw.githubusercontent.com/ps3dev/PSL1GHT/'
              '8ea6e42bc53f8f019c0254b517e7eacec885790a/common/vectormath/ppu/c/vec_aos.h')
CASES = 256
START = """\
.abiversion 2
.text
.globl _start
.type _start,@function
_start:
 lis 14,vectors@ha
 addi 14,14,vectors@l
 lis 16,output@ha
 addi 16,16,output@l
 li 15,0
next_case:
 mr 3,14
 addi 4,14,16
 mr 5,16
 lis 12,cross3@ha
 addi 12,12,cross3@l
 mtctr 12
 bctrl
 ld 6,0(16)
 ld 7,32(14)
 cmpd 6,7
 bne failed
 ld 6,8(16)
 ld 7,40(14)
 cmpd 6,7
 bne failed
 addi 14,14,48
 addi 15,15,1
 cmpdi 15,256
 blt next_case
 li 3,0
 b done
failed:
 addi 3,15,1
done:
 sc
 .size _start,.-_start
.section .rodata,"a",@progbits
.p2align 4
vectors:
.include "vectors.inc"
.section .data,"aw",@progbits
.p2align 4
output:
 .space 16
"""
LINK = """\
OUTPUT_FORMAT("elf64-powerpc")
ENTRY(_start)
PHDRS { code PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }
SECTIONS {
 . = 0x10000;
 .text : { *(.text .text.*) } :code
 . = 0x20000;
 .rodata : { *(.rodata .rodata.*) } :data
 .toc : { *(.toc .toc.*) *(.got) } :data
 .data : { *(.data .data.*) } :data
 /DISCARD/ : { *(.comment) *(.note.GNU-stack) *(.eh_frame) *(.debug*) }
}
"""
TYPES = """\
#include <altivec.h>
typedef vector float vec_float4;
typedef vector unsigned int vec_uint4;
typedef vector unsigned char vec_uchar16;
"""
WRAPPER = """
void cross3(const vec_float4* a,const vec_float4* b,vec_float4* out){*out=_vmathVfCross(*a,*b);}
"""

def sha(data):
    return hashlib.sha256(data).hexdigest()

def vectors(fail=False):
    rng = random.Random(3803)

    def decode(w):
        exp = (w >> 23) & 255
        return Fraction((-1 if w >> 31 else 1) * ((w & 0x7fffff) | ((1 << 23) if exp else 0))) * Fraction(2)**((exp or 1)-150)

    def rounded(v, neg_zero=False):
        if not v:
            return 0x80000000 if neg_zero else 0
        neg = v < 0
        x = abs(v)
        n, d = x.numerator, x.denominator
        e = n.bit_length() - d.bit_length()
        if x < Fraction(2)**e:
            e -= 1
        scale = max(e, -126) - 23
        y = x / Fraction(2)**scale
        q, rem = divmod(y.numerator, y.denominator)
        if 2*rem > y.denominator or (2*rem == y.denominator and q % 2):
            q += 1
        if q == 1 << 24:
            q >>= 1
            e += 1
        if e > 127:
            return (int(neg) << 31) | 0x7f800000
        if e < -126:
            return (int(neg) << 31) | q
        return (int(neg) << 31) | ((e+127) << 23) | (q & 0x7fffff)

    lines = []
    for i in range(CASES):
        a = [(rng.getrandbits(1)<<31)|((110+rng.randrange(35))<<23)|rng.getrandbits(23)
             for j in range(3)] + [0]
        b = [(rng.getrandbits(1)<<31)|((110+rng.randrange(35))<<23)|rng.getrandbits(23)
             for j in range(3)] + [0]
        if i < 32:
            b = a.copy()  # fused cancellation differs from separately rounded products
        out = []
        for j in range(3):
            y, z = (j+1)%3, (j+2)%3
            prev = decode(rounded(decode(a[y])*decode(b[z])))
            delta = prev-decode(a[z])*decode(b[y])
            out.append(rounded(delta, True))
        out.append(0x80000000)  # -(+0 * +0 - +0), by ISA RN then negate
        if fail and i == 127:
            out[3] ^= 1
        lines.append(' .long '+','.join(hex(x) for x in a+b+out)+'\n')
    return ''.join(lines)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator', type=Path)
    p.add_argument('source_header', type=Path, help=SOURCE_URL)
    p.add_argument('--zig', type=Path, required=True, help='local Zig 0.14.1 compiler')
    p.add_argument('--baseline', type=Path)
    a = p.parse_args()
    emulator, zig = a.emulator.resolve(), a.zig.resolve()
    baseline = a.baseline.resolve() if a.baseline else None
    raw = a.source_header.read_bytes()
    if sha(raw) != SOURCE_SHA:
        raise ValueError('PSL1GHT source header not pinned')
    s = raw.decode('ascii').replace('\r\n', '\n')
    # Preserve source copyright and the exact upstream helper plus its permutation constants.
    begin = s.index('#define _VECTORMATH_PERM_X ')
    end = s.index('#define _VECTORMATH_MASK_0xF000',begin)
    cb = s.index('static inline vec_float4 _vmathVfCross(')
    ce = s.index('static inline vec_uint4 _vmathVfToHalfFloatsUnpacked',cb)
    license_text = s[:s.index('*/')+2]
    selected = s[begin:end]+s[cb:ce]
    with tempfile.TemporaryDirectory() as td:
        d = Path(td)
        env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(d/'cache'), ZIG_LOCAL_CACHE_DIR=str(d/'local-cache'))
        def call(cmd):
            r = subprocess.run(cmd, cwd=d, env=env, capture_output=True, text=True, timeout=120)
            return r
        v = call([zig, 'version'])
        if v.returncode or v.stdout.strip() != '0.14.1':
            raise ValueError('expected Zig 0.14.1')
        flags = [zig, 'cc', '-target', 'powerpc64-freestanding', '-mcpu=970', '-mabi=elfv2']
        (d/'cross.c').write_text(license_text+'\n'+TYPES+selected+WRAPPER)
        (d/'start.S').write_text(START)
        (d/'guest.ld').write_text(LINK)
        def compile_(args):
            r = call(flags+args)
            if r.returncode:
                raise ValueError(r.stderr[:1000])
        compile_(['-O2','-ffreestanding','-fno-stack-protector','-fno-pic','-g0','-c','cross.c','-o','cross.o'])
        def build(fail):
            (d/'start.S').write_text(START.replace('.include "vectors.inc"', vectors(fail)))
            compile_(['-c','start.S','-o','start.o'])
            compile_(['-nostdlib','-Wl,-T,guest.ld','start.o','cross.o','-o','cross.elf'])
            return sha((d/'cross.elf').read_bytes())
        def run(exe):
            image = (d/'cross.elf').read_bytes()
            r = call([exe,'--elf','cross.elf','100000'])
            if r.stderr or (d/'cross.elf').read_bytes()!=image:
                raise ValueError('unexpected host result')
            return r.returncode,r.stdout.strip()
        if sha(vectors(False).encode()) != REFERENCE_SHA:
            raise ValueError('reference generation changed')
        digest = build(False)
        if digest != ELF_SHA:
            raise ValueError('compiled ELF differs from pinned 0.14.1 artifact: '+digest)
        print('source_sha256='+SOURCE_SHA+' elf_sha256='+digest)
        if baseline:
            brc, out = run(baseline)
            if brc != 1 or out != 'stop=unsupported-instruction pc=0x100ac opcode=0x1045102e retired=27\nppu.r3=143376':
                raise ValueError('baseline stop differs: '+out)
            print('baseline '+out.replace('\n','; '))
        rc, out = run(emulator)
        if rc or out != 'stop=syscall pc=0x1006c opcode=0x44000002 retired=9736\nppu.r3=0':
            raise ValueError('reference mismatch: '+out)
        print('candidate '+out.replace('\n','; '))
        build(True)
        rc, out = run(emulator)
        if rc or not out.startswith('stop=syscall ') or not out.endswith('\nppu.r3=128'):
            raise ValueError('corrupted expectation not detected: '+out)
        print('negative control '+out.replace('\n','; '))
        print('PSL1GHT VMX cross product: 1024/1024 binary32 lanes exact, one-bit negative control rejected; raw ELF harness, not a PS3 process')
    if a.source_header.read_bytes() != raw:
        raise ValueError('source modified')

if __name__ == '__main__':
    main()
