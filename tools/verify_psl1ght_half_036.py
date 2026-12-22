#!/usr/bin/env python3
"""Build a test-only guest from pinned PSL1GHT code; scalar reference, no SDK/host APIs."""
import argparse
import hashlib
from pathlib import Path
import random
import subprocess
import tempfile
import os

SOURCE_SHA = '0b0ae4bc0ad110469f9ce41269a7de69f5d1a8d455933490abdd7e2f38b3be68'
ELF_SHA = 'f39b13dece6e7efb8191da19cc4163a1d3eac70b33dcb089c08cb73298552940'
REFERENCE_SHA = 'bff205c920912fa4d435c6c42ca4b74964cc2195389abfc2dab4ef080197f257'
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
 lis 12,half8@ha
 addi 12,12,half8@l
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
typedef vector int vec_int4;
typedef vector unsigned int vec_uint4;
typedef vector unsigned short vec_ushort8;
typedef vector unsigned char vec_uchar16;
"""
WRAPPER = """
void half8(const vec_float4* a,const vec_float4* b,vec_ushort8* out){*out=_vmath2VfToHalfFloats(*a,*b);}
"""

def sha(data):
    return hashlib.sha256(data).hexdigest()

def vectors(fail=False):
    rng = random.Random(3600)
    lines = []
    # PSL1GHT conversion is deliberately truncating, flushes half subnormals,
    # and collapses too-large magnitudes incl NaNs to signed infinity.
    def reference(w):
        sign = (w // 2**31) * 2**15
        exponent = (w // 2**23) % 256
        if exponent <= 112:
            return sign
        if exponent >= 143:
            return sign + 31 * 1024
        return sign + (exponent - 112) * 1024 + (w // 8192) % 1024
    for i in range(CASES):
        src = [((i << 23) | rng.getrandbits(23) | ((j & 1) << 31))
               if j < 2 else rng.getrandbits(32) for j in range(8)]
        out = list(map(reference, src))
        if fail and i == 127:
            out[7] ^= 1
        lines.append(' .long ' + ','.join(map(hex, src)) + '\n .short ' + ','.join(map(hex, out)) + '\n')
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
    # Preserve the source copyright notice. Extract exactly the adjacent two
    # upstream functions, not a simulator-specific rewrite. Only typedefs and
    # the test wrapper are new, no SDK shipping or third-party artifact in release.
    begin = s.index('static inline vec_uint4 _vmathVfToHalfFloatsUnpacked')
    end = s.index('#ifndef __GNUC__', begin)
    license_text = s[:s.index('*/')+2]
    selected = s[begin:end]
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
        (d/'half.c').write_text(license_text+'\n'+TYPES+selected+WRAPPER)
        (d/'start.S').write_text(START)
        (d/'guest.ld').write_text(LINK)
        def compile_(args):
            r = call(flags+args)
            if r.returncode:
                raise ValueError(r.stderr[:1000])
        compile_(['-O2','-ffreestanding','-fno-stack-protector','-fno-pic','-g0','-c','half.c','-o','half.o'])
        def build(fail):
            (d/'start.S').write_text(START.replace('.include "vectors.inc"', vectors(fail)))
            compile_(['-c','start.S','-o','start.o'])
            compile_(['-nostdlib','-Wl,-T,guest.ld','start.o','half.o','-o','half.elf'])
            return sha((d/'half.elf').read_bytes())
        def run(exe):
            image = (d/'half.elf').read_bytes()
            r = call([exe,'--elf','half.elf','100000'])
            if r.stderr or (d/'half.elf').read_bytes()!=image:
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
            if brc != 1 or out != 'stop=unsupported-instruction pc=0x10078 opcode=0x10f0038c retired=14\nppu.r3=131072':
                raise ValueError('baseline stop differs: '+out)
            print('baseline '+out.replace('\n','; '))
        rc, out = run(emulator)
        if rc or out != 'stop=syscall pc=0x1006c opcode=0x44000002 retired=22792\nppu.r3=0':
            raise ValueError('reference mismatch: '+out)
        print('candidate '+out.replace('\n','; '))
        build(True)
        rc, out = run(emulator)
        if rc or not out.startswith('stop=syscall ') or not out.endswith('\nppu.r3=128'):
            raise ValueError('corrupted expectation not detected: '+out)
        print('negative control '+out.replace('\n','; '))
        print('PSL1GHT VMX packing: 2048/2048 half words exact, one-bit negative control rejected; raw ELF harness, not a PS3 process')
    if a.source_header.read_bytes() != raw:
        raise ValueError('source modified')

if __name__ == '__main__':
    main()
