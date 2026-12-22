"""Authored Cg matrix + optional immutable public primitives shader extraction.

Only the published shader objects are read when --elf is specified; no ELF
execution, commercial game assets or original external bytes bundled. Matrix
and geometry captures are synthetic probes, not a frame of primitives.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import sys
import tempfile

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'fp-mov-reference'))
from fp import bind
from fixtures import words
from replay import call,build
from oracle import compiled
from prepare import prefix

PINNED='ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b'


def external(elf):
    data=elf.read_bytes()
    if len(data)!=196632 or hashlib.sha256(data).hexdigest()!=PINNED:
        raise ValueError('expected pinned public primitives ELF')
    # Offset ranges of .data symbols _binary_fpshader_fpo_start/end and
    # _binary_vpshader_vpo_start/end in this exact SHA-checked ELF. Verify
    # the Cg container headers, then extract only their ucode ranges.
    objects=((data[0x204d4:0x205a4],0x1b5c,0xd0,2,0xa0,0x10,0xc0),
             (data[0x205a4:0x20874],0x1b5b,0x2d0,9,0x260,0x50,0x280))
    code=[]
    for blob,profile,total,parameters,program_offset,code_size,code_offset in objects:
        header=struct.unpack_from('>8I',blob)
        if header!=(profile,6,total,parameters,32,program_offset,code_size,code_offset) or len(blob)!=total:
            raise ValueError('unexpected pinned Cg object metadata')
        code.append(blob[code_offset:code_offset+code_size])
    fp,vp=code
    assert len(fp)==16 and len(vp)==80
    print('pinned original primitives shader bytes:',len(vp),'VP,',len(fp),'FP; SHA verified')
    return vp,fp


def capture_constants(first,shift,rows=False):
    matrix=(1,0,0,shift,0,1,0,0,0,0,1,0,0,0,0,1)
    raw=struct.pack('>16f',*matrix)
    if rows:
        return b''.join(words((5<<18)|0x1efc,first+i)+raw[16*i:16*(i+1)] for i in range(4))
    return words((17<<18)|0x1efc,first)+raw


def color_program(code):
    # A canonical synthetic FP bind, not a traced guest command. Both the
    # authored and actual pinned Cg FP microcode decode to an identity COL0.
    local=bytes(256)+code
    p=bind(words(0x000408e4,257,0x00041d60,0x02000440),local)
    assert p.source=='col0' and p.lanes==(0,1,2,3) and p.evaluate((1,2,3,4))==(1,2,3,4)
    return p.glsl()


def expected_positions(shift):
    positions=((-1,1),(3,1),(-1,-3));colors=((0,0),(2,0),(0,2))
    vals=[]
    for (x,y),(r,g) in zip(positions,colors):
        row=(x+shift,y,0,1,r,g,0,1)
        vals.extend(struct.unpack('>8I',struct.pack('>8f',*row)))
    return vals


def golden(columns):
    # The unshifted guest positions cover a screen-space triangle (0,0),
    # (8,0),(0,8), with colors (0,0),(2,0),(0,2). Clip-space X shift .5/1
    # translates the whole triangle by 1/2 pixels on the 4x4 attachment.
    # Rays are evaluated at pixel centers; no sample lies on a triangle edge.
    # Left columns are uncovered; covered colors follow dyadic values.
    levels=(32,96,159,223)
    pixels=[]
    for y in range(4):
        for x in range(4):
            pixels.extend((0,0,0,0) if x<columns else (levels[x-columns],levels[y],0,255))
    return bytes(pixels)


def run_captures(root,worker,cc,val,cpu,shader_name,vp,fp,first):
    code=root/(shader_name+'.cmd');code.write_bytes(prefix(vp))
    glsl_frag=color_program(fp)
    identity=root/(shader_name+'-identity.const');identity.write_bytes(capture_constants(first,0))
    vsource,_=call([worker,'vertex',code,identity]);vsource=vsource.decode('ascii')
    assert 'dot(' in vsource and 'f.c[3]' in vsource and 'in3' in vsource
    if cc:
        sub=root/(shader_name+'-spirv');sub.mkdir()
        vspv=build(vsource,'vert',sub,cc,val);fspv=build(glsl_frag,'frag',sub,cc,val)
        shader_hash=hashlib.sha256(vspv.read_bytes()).hexdigest()
    for column,shift,rows in ((0,0,False),(1,.5,True),(2,1,False)):
        cfile=root/(shader_name+f'-{column}.const');cfile.write_bytes(capture_constants(first,shift,rows))
        out,_=call([worker,'cpu',code,cfile]);actual=[int(x,16) for x in out.split()]
        assert actual==expected_positions(shift),shader_name
        source,_=call([worker,'vertex',code,cfile]);assert source.decode('ascii')==vsource
        if cc:
            rgba,diag=call([worker,'render',cfile,vspv,fspv]+(['--require-cpu'] if cpu else []))
            assert bytes.fromhex(rgba.decode('ascii'))==golden(column),(shader_name,column,rgba,diag)
            assert hashlib.sha256(vspv.read_bytes()).hexdigest()==shader_hash
            print(f'{shader_name}, constant x shift {shift}: Vulkan=gold 16/16, same vertex SPIR-V, {diag.strip()}')
    print(f'{shader_name}: 3 independent matrix captures, 9 exact CPU transformed vertices and unchanged color')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('worker',nargs='?');parser.add_argument('--compiler');parser.add_argument('--elf',type=Path)
    parser.add_argument('--vulkan',nargs=2,metavar=('GLSLANG','SPIRV_VAL'));parser.add_argument('--require-cpu',action='store_true')
    a=parser.parse_args()
    authored=bytes.fromhex((HERE/'matrix.hex').read_text())
    if a.compiler:
        with tempfile.TemporaryDirectory() as td:
            b,m=compiled(a.compiler,HERE/'matrix.vcg','vp',Path(td))
            assert b==authored and m==struct.pack('>3I2HB11x',9,1,0,5,0,1)
        print('pinned rsx-cgc authored matrix VP: actual 80-byte compiler output and metadata matched')
        if not a.worker:return
    if not a.worker:parser.error('worker required')
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        cc,val=a.vulkan or (None,None)
        fraw=bytes.fromhex((HERE.parent/'fp-mov-reference'/'identity.hex').read_text())
        run_captures(root,a.worker,cc,val,a.require_cpu,'authored',authored,fraw,0)
        if a.elf:
            vp,fp=external(a.elf)
            run_captures(root,a.worker,cc,val,a.require_cpu,'public-primitives-shaders',vp,fp,256)
        if cc:
            print('96/96 exact RGBA8 if both shader sets were requested; synthetic captures, no primitives frame' if a.elf else '48/48 exact RGBA8; authored synthetic capture')

if __name__=='__main__':main()
