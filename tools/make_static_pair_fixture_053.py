#!/usr/bin/env python3
"""Owned static-pair VP input fixtures and independent exact scalar vertex words.

Only the CPU VP position, color and UV outputs are compared in portable QA.
The complete paired VP+FP reference and Vulkan readback are separate tests.
"""
import argparse
from pathlib import Path
import struct

POS=((-256,256),(768,256),(-256,-768))
TEX=((0,0),(512,0),(0,512))
TEX_SWAP=((0,0),(0,512),(512,0))
COL=((32,64,96,192),(160,64,96,192),(32,192,96,192))
COL_AMENDED=((16,64,96,192),(176,64,96,192),(16,192,96,192))
MODES=("vp","const-identity","const-shift1","const-shift2","input-identity","input-uv","input-color")
SCENES=(("identity","const-identity","input-identity",0,TEX,COL),
        ("shift1","const-shift1","input-identity",0.5,TEX,COL),
        ("shift2","const-shift2","input-identity",1,TEX,COL),
        ("tex-swap","const-identity","input-uv",0,TEX_SWAP,COL),
        ("color-mutated","const-identity","input-color",0,TEX,COL_AMENDED))

def words(*v):
    return struct.pack(">"+str(len(v))+"I",*v)

def vp_prefix():
    # Independent authored grammar: output UV then color, then DP4 rows at
    # a distinct constant base (16), not imported shader bytecode.
    def instruction(op,input_,constant,out,mask,end=False):
        a=0x401f9c6c
        h=op<<22|constant<<12|input_<<8|0x0d
        k=0x8106c083 if op==1 else 0x8106c0c3
        t=0x60400000|mask<<13|0x1f80|out<<2|int(end)
        return words(a,h,k,t)
    vp=instruction(1,2,0,7,15)+instruction(1,1,0,1,15)
    for i in range(4):
        vp+=instruction(7,0,16+i,0,1<<(3-i),i==3)
    return words(0x00081e9c,0,0,(len(vp)//4)<<18|0x0b80)+vp

def matrix(shift, split=False):
    data=struct.pack(">16f",1,0,0,shift,0,1,0,0,0,0,1,0,0,0,0,1)
    if split:return b"".join(words((5<<18)|0x1efc,16+i)+data[i*16:i*16+16] for i in range(4))
    return words((17<<18)|0x1efc,16)+data

def payload(tex,col):
    packed=lambda c:sum(v<<(8*i) for i,v in enumerate(c))
    return struct.pack(">12i3I",*(v for pair in POS+tex for v in pair),*(packed(c) for c in col))

def image(mode):
    if mode=="vp":return vp_prefix()
    if mode.startswith("const-"):
        shift={"const-identity":0,"const-shift1":0.5,"const-shift2":1}[mode]
        return matrix(shift,split=mode=="const-shift1")
    if mode=="input-identity":return payload(TEX,COL)
    if mode=="input-uv":return payload(TEX_SWAP,COL)
    if mode=="input-color":return payload(TEX,COL_AMENDED)
    raise ValueError(mode)

def expected(shift,tex,col):
    rows=[]
    for (x,y),(u,v),color in zip(POS,tex,col):
        # Independent exact scalar expressions, not emulator output.
        values=(x/256+shift,y/256,0,1,*[c/256 for c in color],u/256,v/256,0,1)
        bits=struct.unpack(">12I",struct.pack(">12f",*values))
        rows.append("".join(f"{n:08x} " for n in bits))
    return rows

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",type=Path)
    parser.add_argument("--mode",choices=MODES,default="vp")
    args=parser.parse_args()
    args.output.write_bytes(image(args.mode))

if __name__=="__main__":
    main()
