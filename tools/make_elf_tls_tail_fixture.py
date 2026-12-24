#!/usr/bin/env python3
"""Authored compact PPC64 ELF with a zero-file PT_TLS at a low RW load end."""
import argparse
from pathlib import Path
import struct
from make_cell_thread_fixture import PH, TLS_PH, image as compact_image

def image():
    blob=bytearray(compact_image('zero-only'))
    # Keep the existing authored guest and its ordinary static/global data
    # independent. Place all LOAD file offsets on 4 KiB aligned boundaries
    # and order the LOAD entries by VA. The two additional section headers
    # explicitly describe the new ordinary bytes and uninitialized TLS.
    old_rw=bytes(blob[0x300:0x340]);old_text=bytes(blob[0x800:0xa40])
    rw_hdr=bytes(blob[PH+56:PH+2*56]);text_hdr=bytes(blob[PH+3*56:PH+4*56])
    offset=0x4000;address=0x25000;size=0x20
    blob.extend(bytes(offset+size-len(blob)))
    blob[0x3000:0x3040]=old_rw;blob[0x2000:0x2240]=old_text
    blob[PH+56:PH+2*56]=text_hdr;blob[PH+3*56:PH+4*56]=rw_hdr
    for slot,off in ((0,0),(1,0x2000),(3,0x3000)):
        struct.pack_into('>Q',blob,PH+slot*56+8,off)
        struct.pack_into('>Q',blob,PH+slot*56+48,0x1000)
    struct.pack_into('>Q',blob,0x500+64+24,0x2000) # .text
    struct.pack_into('>Q',blob,0x500+5*64+24,0x3000) # .data.sceFStub
    names_size=struct.unpack_from('>Q',blob,0x500+7*64+32)[0]
    names=b'.data.tls_tail\0.tbss\0'
    blob[0x400+names_size:0x400+names_size+len(names)]=names
    struct.pack_into('>Q',blob,0x500+7*64+32,names_size+len(names))
    struct.pack_into('>H',blob,60,10)
    struct.pack_into('>IIQQQQIIQQ',blob,0x500+8*64,names_size,1,3,address,offset,size,0,0,16,0)
    struct.pack_into('>IIQQQQIIQQ',blob,0x500+9*64,names_size+len(b'.data.tls_tail\0'),8,0x403,
                     address+size,offset+size,12,0,0,16,0)
    for i in range(size): blob[offset+i]=0xa0+i
    struct.pack_into('>H',blob,56,6)
    struct.pack_into('>IIQQQQQQ',blob,PH+5*56,1,6,offset,address,address,size,size,0x1000)
    struct.pack_into('>IIQQQQQQ',blob,TLS_PH,7,4,offset+size,address+size,address+size,0,12,16)
    return bytes(blob)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.parse_args().output.write_bytes(image())
