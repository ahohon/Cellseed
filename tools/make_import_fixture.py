#!/usr/bin/env python3
"""Generate a small original PPC64 big-endian ELF to exercise static import diagnostics."""
import argparse
from pathlib import Path
import struct


def image():
    # Deliberately disjoint file/virtual layouts: a parser must translate VAs.
    src=0x10000
    blob=bytearray(0x700)
    def put(off, fmt, *values):
        struct.pack_into('>'+fmt,blob,off,*values)
    blob[:16]=b'\x7fELF\x02\x02\x01\x66'.ljust(16,b'\0')
    put(16,'HHIQQQIHHHHHH',2,21,1,src+0x100,64,0x500,0,64,56,3,64,8,7)
    def ph(i,typ,flags,off,va,length,align):
        put(64+i*56,'IIQQQQQQ',typ,flags,off,va,va,length,length,align)
    ph(0,1,5,0,src,0x230,0x100)
    ph(1,1,6,0x300,0x23000,12,0x100)
    ph(2,0x60000002,0,0x200,src+0x200,40,4)
    put(0x100,'I',0x4e800020)  # blr, never executed
    def record(off,name,ids,slots,n):
        put(off,'IHH9I',0x2c000001,9,n,0,0,src+name,src+ids,slots,0,0,0,0)
    record(0x140,0x1b0,0x1d0,0x23000,2)
    record(0x16c,0x1c0,0x1d8,0x23008,1)
    blob[0x1b0:0x1b0+11]=b'cellGcmSys\0'
    blob[0x1c0:0x1c0+14]=b'sysPrxForUser\0'
    # gcmGetCurrentField is a real FNID deliberately not named in the tiny catalog.
    put(0x1d0,'III',0xdc09357e,0xc8f3bd09,0x8461e528)
    put(0x200,'10I',40,0x1b434cec,2,0,src+0x140,src+0x140,src+0x140,src+0x198,0x01010000,0)
    put(0x300,'III',src+0x100,src+0x100,src+0x100)
    names=b'\0.text\0.lib.stub\0.rodata.sceResident\0.rodata.sceFNID\0.data.sceFStub\0.sys_proc_prx_param\0.shstrtab\0'
    blob[0x400:0x400+len(names)]=names
    def sec(i,name,t,flags,va,off,n,align=4):
        put(0x500+i*64,'IIQQQQIIQQ',names.index(name+b'\0'),t,flags,va,off,n,0,0,align,0)
    sec(1,b'.text',1,6,src+0x100,0x100,4)
    sec(2,b'.lib.stub',1,2,src+0x140,0x140,88)
    sec(3,b'.rodata.sceResident',1,2,src+0x1b0,0x1b0,30)
    sec(4,b'.rodata.sceFNID',1,2,src+0x1d0,0x1d0,12)
    sec(5,b'.data.sceFStub',1,3,0x23000,0x300,12)
    sec(6,b'.sys_proc_prx_param',1,2,src+0x200,0x200,40)
    sec(7,b'.shstrtab',3,0,0,0x400,len(names),1)
    return bytes(blob)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.parse_args().output.write_bytes(image())
