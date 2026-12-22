#!/usr/bin/env python3
"""Build original direct-entry PPC64 ET_EXEC examples for the one-function runtime."""
import argparse
from pathlib import Path
import struct
from make_import_fixture import image as metadata_image


def image(unknown=False, descriptor=False):
    data=bytearray(metadata_image())
    data.extend(bytes(0xb00-len(data)))
    def put(off, fmt, *values):
        struct.pack_into('>'+fmt,data,off,*values)
    prog=0x18000
    put(24,"Q",prog)
    put(56,"H",4)
    put(64+3*56,"IIQQQQQQ",1,5,0x800,prog,prog,0x240,0x240,0x100)
    put(64+56+40,"Q",0x1000)  # guest stack in RW BSS, no host-supplied stack hack
    put(0x500+64+16,"QQQ",prog,0x800,0x240)
    words=[]
    failures=[]
    def expect_eq(reg,imm):
        words.append(0x2c200000|(reg<<16)|imm)  # cmpdi reg,imm
        failures.append(len(words)); words.append(0)  # bne fail
    def call(target):
        words.append(0x48000001 | ((target-(prog+len(words)*4)) & 0x03fffffc))
    # Caller sets its own aligned stack and TOC, issues two verified LV2 sleeps,
    # and calls the guest stub exactly as ordinary code calls a local entry.
    words += [0x3c200002,0x60213f00,0x38401357,0x38600017,0x3960008d,0x44000002]
    call(prog+0x100)
    expect_eq(3,23); expect_eq(2,0x1357)
    words += [0x38601388,0x3960008e,0x44000002] # 5000 virtual seconds
    call(prog+(0x200 if unknown else 0x100))
    words += [0x39001388,0x1d0803e8,0x1d0803e8,0x39080017,0x7c684278]
    # r8 = 5000*1000*1000+23 XOR returned 64-bit time. High word matters.
    expect_eq(8,0); expect_eq(2,0x1357)
    words += [0x3d000002,0x61083f00,0x7c284278]  # check r1 restored
    expect_eq(8,0)
    words += [0x38600000,0x48000008]
    fail=len(words)
    words += [0x38600009,0x39600003,0x44000002]
    for i in failures: words[i]=0x40820000|((fail-i)*4)
    put(0x800,f"{len(words)}I",*words)
    def wrapper(off,slot):
        # Original implementation of the PSL1GHT call contract. No host bypass:
        # save LR and caller TOC, follow patched slot to [entry32,TOC32], bctrl,
        # restore both caller registers and branch back to the caller.
        w=[0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,   # mflr r10;stdu;std;std
           0x3d200000|((slot+0x8000)>>16),0x81290000|(slot&0xffff),
           0x81890000,0x80490004,0x7d8903a6,0x4e800421, # lwz target/TOC;mtctr;bctrl
           0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020]
        put(off,f"{len(w)}I",*w)
    wrapper(0x900,0x23008)
    wrapper(0xa00,0x23000)
    put(0x300,"III",prog+0x200,prog+0x200,prog+0x100)
    if descriptor:
        # ELFv1 entry descriptor with PSL1GHT post-link compact pair in the tail.
        put(24,"Q",prog+0x240); put(60,"H",9)
        put(64+3*56+32,"QQ",0x258,0x258)
        put(0xa40,"QQQ",prog,0x1357,(prog<<32)|0x1357)
        names_size=struct.unpack_from(">Q",data,0x500+7*64+32)[0]
        data[0x400+names_size:0x400+names_size+5]=b".opd\0"
        put(0x500+7*64+32,"Q",names_size+5)
        put(0x700,"IIQQQQIIQQ",names_size,1,2,prog+0x240,0xa40,24,0,0,8,0)
    return bytes(data)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path)
    p.add_argument("--unknown",action="store_true")
    p.add_argument("--elf-v1",action="store_true")
    args=p.parse_args()
    args.output.write_bytes(image(args.unknown,args.elf_v1))
