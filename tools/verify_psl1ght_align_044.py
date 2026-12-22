#!/usr/bin/env python3
"""Build dynamic insert and scalar-splat guests from pinned PSL1GHT code."""
import argparse
import hashlib
from pathlib import Path
import random
import subprocess
import tempfile
import os

SOURCE_SHA = '0b0ae4bc0ad110469f9ce41269a7de69f5d1a8d455933490abdd7e2f38b3be68'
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
    'insert': dict(elf='d01939776044e967f20ec24db7b4462b5f1450d107a2752bd82dbb3141e094ba',
                   reference='3a4cbd67d131e675855f0b2929c375c351ad9a320b684e9952f3734b9f3e92ee',
                   before='stop=unsupported-instruction pc=0x100a0 opcode=0x7c80304c retired=21\nppu.r3=131072',
                   after='stop=syscall pc=0x10070 opcode=0x44000002 retired=9480\nppu.r3=0'),
    'splat': dict(elf='ad2e71e80f3bdf828c74eae30cf83e9e6217bdf46176a7155e88e77931818aec',
                  reference='5d8d75b1df406e16beadae0c95a51a475beab640c67347cfc17c18399359cae4',
                  before='stop=unsupported-instruction pc=0x10090 opcode=0x7c60180c retired=17\nppu.r3=139312',
                  after='stop=syscall pc=0x10070 opcode=0x44000002 retired=6922\nppu.r3=0'),
}

def sha(data):
    return hashlib.sha256(data).hexdigest()

def insert_vectors(fail=False):
    rng=random.Random(4400)
    lines=[]
    for i in range(CASES):
        a=[rng.getrandbits(32) for j in range(4)]
        b=[rng.getrandbits(32) for j in range(4)]
        if i<4:a=[0,0x80000000,0x7f800001,0xff800000];b=[0xffffffff,0x7fc12345,0x007fffff,1]
        slot=i%4;out=a.copy();out[slot]=b[slot]
        if fail and i==127:out[3]^=1
        lines.append(' .long '+','.join(hex(x) for x in a+b+out+[slot,0,0,0])+'\n')
    return ''.join(lines)

def splat_vectors(fail=False):
    rng=random.Random(4401)
    lines=[]
    for i in range(CASES):
        x=rng.getrandbits(32)
        if i<8:x=[0,0x80000000,1,0x7f800000,0x7f800001,0xffffffff,0x80000001,0x007fffff][i]
        out=[x]*4
        if fail and i==127:out[3]^=1
        lines.append(' .long '+','.join(hex(y) for y in [x,0,0,0]+out)+'\n')
    return ''.join(lines)

def program(raw,mode):
    s=raw.decode('ascii').replace('\r\n','\n')
    prefix=s[:s.index('*/')+2]+'\n#include <altivec.h>\n#include <stddef.h>\ntypedef vector float vec_float4;\ntypedef vector unsigned int vec_uint4;\ntypedef vector unsigned char vec_uchar16;\n'
    if mode=='insert':
        mask=s[s.index('#define _VECTORMATH_MASK_0xF000'):s.index('#define _VECTORMATH_MASK_0x0F00')]
        begin=s.index('static inline vec_float4 _vmathVfInsert(');end=s.index('#define _vmathVfGetElement',begin)
        return prefix+mask+s[begin:end]+'\nvoid insert4(const vec_float4* a,const vec_float4* b,vec_float4* out,int slot){*out=_vmathVfInsert(*a,*b,slot);}\n'
    begin=s.index('static inline vec_float4 _vmathVfSplatScalar(');end=s.index('#endif',begin)
    return prefix+s[begin:end]+'\nvoid splat4(const unsigned* a,vec_uint4* out){*out=_vmathVuiSplatScalar(*a);}\n'

def start(mode, table):
    if mode=='insert':
        return START.replace('cross3','insert4').replace(' mr 5,16',' mr 5,16\n lwz 6,48(14)').replace(' addi 14,14,48',' addi 14,14,64').replace('.include "vectors.inc"',table)
    return START.replace('cross3','splat4').replace(' lis 14,vectors@ha',' lis 1,stack_end@ha\n addi 1,1,stack_end@l\n lis 14,vectors@ha').replace(' addi 4,14,16\n mr 5,16',' mr 4,16').replace(' ld 7,32(14)',' ld 7,16(14)').replace(' ld 7,40(14)',' ld 7,24(14)').replace(' addi 14,14,48',' addi 14,14,32').replace('.include "vectors.inc"',table).replace(' .space 16',' .space 16\n.p2align 4\n .space 32\nstack_end:')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator',type=Path)
    p.add_argument('vec_header',type=Path,help=SOURCE_URL)
    p.add_argument('--zig',type=Path,required=True,help='local Zig 0.14.1 compiler')
    p.add_argument('--baseline',type=Path)
    a=p.parse_args()
    emulator,zig=a.emulator.resolve(),a.zig.resolve()
    baseline=a.baseline.resolve() if a.baseline else None
    raw=a.vec_header.read_bytes()
    if sha(raw)!=SOURCE_SHA:raise ValueError('PSL1GHT source header not pinned')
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
            (d/(mode+'.c')).write_text(program(raw,mode))
            compile_(['-O2','-ffreestanding','-fno-stack-protector','-fno-pic','-g0','-c',mode+'.c','-o',mode+'.o'])
            vfun=insert_vectors if mode=='insert' else splat_vectors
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
            print(mode+' source_sha256='+SOURCE_SHA+' elf_sha256='+digest)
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
        print('PSL1GHT VMX alignment: insert 1024/1024, splat 1024/1024 raw lanes exact; both negative controls rejected; raw ELF harness, not a PS3 process')
    if a.vec_header.read_bytes()!=raw:raise ValueError('source modified')

if __name__=='__main__':
    main()
