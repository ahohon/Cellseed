#!/usr/bin/env python3
"""Build a test-only guest from pinned PSL1GHT libsimdmath extrema/difference functions."""
import argparse
import hashlib
from fractions import Fraction
from pathlib import Path
import random
import math
import struct
import subprocess
import tempfile
import os

SOURCE_DIR = ('https://raw.githubusercontent.com/ps3dev/PSL1GHT/'
              '8ea6e42bc53f8f019c0254b517e7eacec885790a/common/libsimdmath/ppu/simdmath/')
SOURCES = {
    '_vec_utils.h': ('f49698c17c996a7debc51e640cde3c67d89a31ca8ec5f331116ea450cb667d89',
                     'static inline vector float\n__vec_splatsf4', 'static inline vector signed int'),
    '_fmaxf4.h': ('f7cac9332001bfe7f292d43fd39bbb6d235fbd20342d26bba1bedc481c9ef4f5',
                   'static inline vector float\n_fmaxf4','#endif'),
    '_fminf4.h': ('21145d1bd4069bde975d35f1dbc35653b26c628eb616facef4b5e261d80aec10',
                   'static inline vector float\n_fminf4','#endif'),
    '_fdimf4.h': ('085e09770b0d157551b7b898d4c2a87c133652c0b368e7d51f482520f1db8753',
                   'static inline vector float\n_fdimf4','#endif'),
}
ELF_SHA = 'cb9ff5d622933f973d83c0e1b92f2b623da2c05c24c6ee8d6951eda676548c56'
REFERENCE_SHA = '6b3a9116ad69c24f40a20e267bce7b5706234ca7acd11e795f1e896d2e6f22d7'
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

def sha(data):
    return hashlib.sha256(data).hexdigest()

def vectors(fail=False):
    rng=random.Random(4300)
    edge=[0,0x80000000,1,0x80000001,0x007fffff,0x807fffff,0x00800000,0x80800000,0x00800001,0x80800001,0x3f7fffff,0x3f800000,0x3f800001,0xbf800000,0x40000000,0xc0000000,0x7f7fffff,0xff7fffff,0x7f800000,0xff800000,0x7f800001,0xff800011,0x7fc12345,0xffc54321,0x01000000,0x01800000,0x7f7ffffe]
    def dec(w):
        return struct.unpack('>f',struct.pack('>I',w))[0]
    def extrema(a,b,minimum):
        x,y=dec(a),dec(b)
        if math.isnan(x):return a|0x00400000
        if math.isnan(y):return b|0x00400000
        if x==0 and y==0:return (a|b) if minimum else (a&b)
        return a if (x<y if minimum else x>y) else b
    def rnd(v):
        if not v:return 0
        n,d=v.numerator,v.denominator
        e=n.bit_length()-d.bit_length()
        if v<Fraction(2)**e:e-=1
        qx=v/Fraction(2)**(max(e,-126)-23)
        q,rem=divmod(qx.numerator,qx.denominator)
        if 2*rem>qx.denominator or (2*rem==qx.denominator and q%2):q+=1
        if q==1<<24:q>>=1;e+=1
        if e>127:return 0x7f800000
        if e< -126:return q
        return ((e+127)<<23)|(q&0x7fffff)
    def dim(a,b):
        x,y=dec(a),dec(b)
        if not x>y:return 0
        if math.isinf(x) or math.isinf(y):return 0x7f800000
        return rnd(Fraction(x)-Fraction(y))
    lines=[]
    for i in range(CASES):
        a=[];b=[]
        for j in range(4):
            k=i*4+j
            if k<len(edge)**2:a.append(edge[k//len(edge)]);b.append(edge[k%len(edge)])
            else:a.append(rng.getrandbits(32));b.append(rng.getrandbits(32))
        out=[extrema(x,y,False) for x,y in zip(a,b)]+[extrema(x,y,True) for x,y in zip(a,b)]+[dim(x,y) for x,y in zip(a,b)]
        if fail and i==127:out[11]^=1
        lines.append(' .long '+','.join(hex(x) for x in a+b+out)+'\n')
    return ''.join(lines)

def program(headers):
    out='#include <altivec.h>\n'
    for name,(_,begin,end) in SOURCES.items():
        raw=headers[name].decode('ascii').replace('\r\n','\n')
        p=raw.index(begin);q=raw.index(end,p)
        # Exact upstream function body plus complete copyright notice.
        out+=raw[:raw.index('*/')+2]+'\n'+raw[p:q]+'\n'
    return out+'\nvoid compare4(const vector float* a,const vector float* b,vector float* out){out[0]=_fmaxf4(*a,*b);out[1]=_fminf4(*a,*b);out[2]=_fdimf4(*a,*b);}\n'

def start(table):
    s=START.replace('cross3','compare4')
    begin=s.index(' ld 6,0(16)')
    end=s.index(' addi 15,15,1',begin)
    check=''.join(' ld 6,%d(16)\n ld 7,%d(14)\n cmpd 6,7\n bne failed\n'%(8*j,32+8*j) for j in range(6))+' addi 14,14,80\n'
    s=s[:begin]+check+s[end:]
    return s.replace(' .space 16',' .space 48').replace('.include "vectors.inc"',table)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator',type=Path)
    p.add_argument('source_dir',type=Path,help=SOURCE_DIR+' (four headers)')
    p.add_argument('--zig',type=Path,required=True,help='local Zig 0.14.1 compiler')
    p.add_argument('--baseline',type=Path)
    a=p.parse_args()
    emulator,zig=a.emulator.resolve(),a.zig.resolve()
    baseline=a.baseline.resolve() if a.baseline else None
    headers={name:(a.source_dir/name).read_bytes() for name in SOURCES}
    if any(sha(headers[name])!=info[0] for name,info in SOURCES.items()):
        raise ValueError('PSL1GHT input headers not pinned')
    with tempfile.TemporaryDirectory() as td:
        d=Path(td)
        env=dict(os.environ,ZIG_GLOBAL_CACHE_DIR=str(d/'cache'),ZIG_LOCAL_CACHE_DIR=str(d/'local-cache'))
        def call(cmd):
            return subprocess.run(cmd,cwd=d,env=env,capture_output=True,text=True,timeout=120)
        v=call([zig,'version'])
        if v.returncode or v.stdout.strip()!='0.14.1':raise ValueError('expected Zig 0.14.1')
        flags=[zig,'cc','-target','powerpc64-freestanding','-mcpu=970','-mabi=elfv2']
        def compile_(args):
            r=call(flags+args)
            if r.returncode:raise ValueError(r.stderr[:1000])
        (d/'guest.ld').write_text(LINK)
        (d/'compare.c').write_text(program(headers))
        compile_(['-O2','-ffreestanding','-fno-stack-protector','-fno-pic','-g0','-c','compare.c','-o','compare.o'])
        if sha(vectors().encode())!=REFERENCE_SHA:raise ValueError('reference generation changed')
        def build(fail):
            (d/'start.S').write_text(start(vectors(fail)))
            compile_(['-c','start.S','-o','start.o'])
            compile_(['-nostdlib','-Wl,-T,guest.ld','start.o','compare.o','-o','compare.elf'])
            return sha((d/'compare.elf').read_bytes())
        def run(exe):
            image=(d/'compare.elf').read_bytes()
            r=call([exe,'--elf','compare.elf','100000'])
            if r.stderr or (d/'compare.elf').read_bytes()!=image:raise ValueError('unexpected host result')
            return r.returncode,r.stdout.strip()
        digest=build(False)
        if digest!=ELF_SHA:raise ValueError('compiled ELF differs from pinned artifact: '+digest)
        print('elf_sha256='+digest+' reference_sha256='+REFERENCE_SHA)
        if baseline:
            rc,out=run(baseline)
            if rc!=1 or out!='stop=unsupported-instruction pc=0x100bc opcode=0x10421c0a retired=15\nppu.r3=131072':
                raise ValueError('baseline stop differs: '+out)
            print('baseline '+out.replace('\n','; '))
        rc,out=run(emulator)
        if rc or out!='stop=syscall pc=0x100ac opcode=0x44000002 retired=13320\nppu.r3=0':
            raise ValueError('reference mismatch: '+out)
        print('candidate '+out.replace('\n','; '))
        build(True)
        rc,out=run(emulator)
        if rc or not out.startswith('stop=syscall ') or not out.endswith('\nppu.r3=128'):
            raise ValueError('corrupted expectation not detected: '+out)
        print('negative control '+out.replace('\n','; '))
        print('PSL1GHT SIMD extrema/difference: 3072/3072 binary32 lanes exact; negative control rejected; raw ELF harness, not a PS3 process')
    if any((a.source_dir/name).read_bytes()!=headers[name] for name in SOURCES):
        raise ValueError('source modified')

if __name__=='__main__':
    main()
