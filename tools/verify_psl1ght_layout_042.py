#!/usr/bin/env python3
"""Build dot and transpose guests from pinned PSL1GHT code; independent oracles."""
import argparse
import hashlib
from fractions import Fraction
from pathlib import Path
import random
import subprocess
import tempfile
import os

SOURCE_SHA = '0b0ae4bc0ad110469f9ce41269a7de69f5d1a8d455933490abdd7e2f38b3be68'
MATRIX_SHA = "e80d6c8cda641975553d388d65f901df231d1e569b032e5ff8e77276c0f4ec6d"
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

CASES_INFO = {
    'dot': dict(elf='ca3d2c298d6047f3c24bf22fc7bbf2a0a9e6dad1857e8f770539382f305a24f0',
                reference='0114f514a084f4c817b1684813e42844f6bdffc48e1fbd408268f4d970de1374',
                before='stop=unsupported-instruction pc=0x10080 opcode=0x1063192c retired=16\nppu.r3=131072',
                after='stop=syscall pc=0x1006c opcode=0x44000002 retired=7688\nppu.r3=0'),
    'transpose': dict(elf='b8dde24b5494419d0922e9dd151a1bba375eff50cc57beb01acdeacf02e7eb5c',
                      reference='d4e5b6a4f1e4be0b66e7312b4b641ba2ec50f9934cd35c1f570d593e63a30723',
                      before='stop=unsupported-instruction pc=0x100f4 opcode=0x1082188c retired=20\nppu.r3=131072',
                      after='stop=syscall pc=0x100c8 opcode=0x44000002 retired=25096\nppu.r3=0'),
}

def sha(data):
    return hashlib.sha256(data).hexdigest()

def dot_vectors(fail=False):
    rng = random.Random(4200)
    def dec(w):
        e=(w>>23)&255
        return Fraction((-1 if w>>31 else 1)*((w&0x7fffff)|((1<<23) if e else 0)))*Fraction(2)**((e or 1)-150)
    def rnd(v):
        if not v:return 0
        neg=v<0;x=abs(v);n,d=x.numerator,x.denominator
        e=n.bit_length()-d.bit_length()
        if x<Fraction(2)**e:e-=1
        y=x/Fraction(2)**(max(e,-126)-23)
        q,rem=divmod(y.numerator,y.denominator)
        if 2*rem>y.denominator or (2*rem==y.denominator and q%2):q+=1
        if q==1<<24:q>>=1;e+=1
        if e>127:return (int(neg)<<31)|0x7f800000
        if e< -126:return (int(neg)<<31)|q
        return (int(neg)<<31)|((e+127)<<23)|(q&0x7fffff)
    lines=[]
    for i in range(CASES):
        a=[(rng.getrandbits(1)<<31)|((110+rng.randrange(35))<<23)|rng.getrandbits(23) for j in range(4)]
        b=[(rng.getrandbits(1)<<31)|((110+rng.randrange(35))<<23)|rng.getrandbits(23) for j in range(4)]
        prod=[dec(a[j])*dec(b[j]) for j in range(4)]
        mid=[dec(rnd(dec(rnd(prod[j]))+prod[(j+1)%4])) for j in range(4)]
        out=[rnd(mid[j]+mid[(j+2)%4]) for j in range(4)]
        if fail and i==127:out[3]^=1
        lines.append(' .long '+','.join(hex(x) for x in a+b+out)+'\n')
    return ''.join(lines)

def transpose_vectors(fail=False):
    rng=random.Random(4201)
    lines=[]
    for i in range(CASES):
        a=[rng.getrandbits(32) for j in range(16)]
        if i==0:a=list(range(16))
        if i==1:a=[0,0x80000000,0x7f800000,0xff800000,0x7fc12345,0x7f800001,0xff800001,0xffffffff,0x007fffff,1,0x80000001,0x00800000,0x7fffffff,0x80000000,0x3f800000,0x40000000]
        out=[a[(j%4)*4+j//4] for j in range(16)]
        if fail and i==127:out[15]^=1
        lines.append(' .long '+','.join(hex(x) for x in a+out)+'\n')
    return ''.join(lines)

def program(raw, mode):
    s=raw.decode('ascii').replace('\r\n','\n')
    license=s[:s.index('*/')+2]
    common=license+'\n#include <altivec.h>\ntypedef vector float vec_float4;\n'
    if mode=='dot':
        begin=s.index('static inline vec_float4 _vmathVfDot3(')
        end=s.index('static inline vec_float4 _vmathVfCross(',begin)
        # Exact two adjacent upstream helpers; only dot4 is called.
        return common+s[begin:end]+'\nvoid dot4(const vec_float4* a,const vec_float4* b,vec_float4* out){*out=_vmathVfDot4(*a,*b);}\n'
    begin=s.index('static inline void vmathM4Transpose(')
    end=s.index('static inline void vmathM4Inverse(',begin)
    return common+'typedef struct {vec_float4 vec128;} VmathVector4;\ntypedef struct {VmathVector4 col0,col1,col2,col3;} VmathMatrix4;\n'+s[begin:end]+'\nvoid transpose4(const VmathMatrix4* a,VmathMatrix4* out){vmathM4Transpose(out,a);}\n'

def start(mode, table):
    if mode=='dot':
        return START.replace('cross3','dot4').replace('.include "vectors.inc"',table)
    s=START.replace('cross3','transpose4').replace(' addi 4,14,16\n mr 5,16',' mr 4,16')
    begin=s.index(' ld 6,0(16)')
    end=s.index(' addi 15,15,1',begin)
    check=''.join(' ld 6,%d(16)\n ld 7,%d(14)\n cmpd 6,7\n bne failed\n'%(8*j,64+8*j) for j in range(8))+' addi 14,14,128\n'
    s=s[:begin]+check+s[end:]
    return s.replace(' .space 16',' .space 64').replace('.include "vectors.inc"',table)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator',type=Path)
    p.add_argument('vec_header',type=Path,help=SOURCE_URL)
    p.add_argument('mat_header',type=Path,help=SOURCE_URL.replace('vec_aos.h','mat_aos.h'))
    p.add_argument('--zig',type=Path,required=True,help='local Zig 0.14.1 compiler')
    p.add_argument('--baseline',type=Path)
    a=p.parse_args()
    emulator,zig=a.emulator.resolve(),a.zig.resolve()
    baseline=a.baseline.resolve() if a.baseline else None
    headers={'dot':a.vec_header.read_bytes(),'transpose':a.mat_header.read_bytes()}
    if sha(headers['dot'])!=SOURCE_SHA or sha(headers['transpose'])!=MATRIX_SHA:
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
        for mode,meta in CASES_INFO.items():
            (d/(mode+'.c')).write_text(program(headers[mode],mode))
            compile_(['-O2','-ffreestanding','-fno-stack-protector','-fno-pic','-g0','-c',mode+'.c','-o',mode+'.o'])
            vfun=dot_vectors if mode=='dot' else transpose_vectors
            if sha(vfun().encode())!=meta['reference']:raise ValueError('reference generation changed')
            def build(fail):
                (d/(mode+'-start.S')).write_text(start(mode,vfun(fail)))
                compile_(['-c',mode+'-start.S','-o',mode+'-start.o'])
                compile_(['-nostdlib','-Wl,-T,guest.ld',mode+'-start.o',mode+'.o','-o',mode+'.elf'])
                return sha((d/(mode+'.elf')).read_bytes())
            def run(exe):
                image=(d/(mode+'.elf')).read_bytes()
                r=call([exe,'--elf',mode+'.elf','100000'])
                if r.stderr or (d/(mode+'.elf')).read_bytes()!=image:raise ValueError('unexpected host result')
                return r.returncode,r.stdout.strip()
            digest=build(False)
            if digest!=meta['elf']:raise ValueError('compiled ELF differs from pinned artifact: '+digest)
            print(mode+' source_sha256='+sha(headers[mode])+' elf_sha256='+digest)
            if baseline:
                rc,out=run(baseline)
                if rc!=1 or out!=meta['before']:raise ValueError('baseline stop differs: '+out)
                print('baseline '+out.replace('\n','; '))
            rc,out=run(emulator)
            if rc or out!=meta['after']:raise ValueError('reference mismatch: '+out)
            print('candidate '+out.replace('\n','; '))
            build(True)
            rc,out=run(emulator)
            if rc or not out.startswith('stop=syscall ') or not out.endswith('\nppu.r3=128'):
                raise ValueError('corrupted expectation not detected: '+out)
            print('negative control '+out.replace('\n','; '))
        print('PSL1GHT VMX layout: dot 1024/1024, transpose 4096/4096 lanes exact; both negative controls rejected; raw ELF harness, not a PS3 process')
    if a.vec_header.read_bytes()!=headers['dot'] or a.mat_header.read_bytes()!=headers['transpose']:
        raise ValueError('source modified')

if __name__=='__main__':
    main()
