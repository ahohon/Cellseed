#!/usr/bin/env python3
"""Owned PS3 compact TLS fixture for real Lv2Process PPU thread pair."""
import struct
from make_ppu_thread_tls_fixture import image as base_image
def image(mode='normal'):
    case=mode if mode in ('bad-descriptor','detached','worker-fault','bad-tls') else 'normal'
    b=bytearray(base_image(case));ph=0xd00;prog=0x18000;data=0x23000
    headers=bytes(b[0xb00:0xc18]);b.extend(bytes(ph+len(headers)-len(b)));b[0xb00:0xd00]=bytes(0x200);b[ph:ph+len(headers)]=headers
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(32,'Q',ph)
    put(ph+3*56+32,'QQ',0x500,0x500)
    put(0x500+64+16,'QQQ',prog,0x800,0x500)
    put(ph+56+32,'Q',0x70)
    # First record imports TLS and identity; second retains thread create.
    b[0x1b0:0x1be]=b'sysPrxForUser\0'
    put(0x1d0,'II',0x744680a2,0x350d454e)
    put(0x300,'II',prog+0x300,prog+0x340)
    put(0x348,'II',prog+0x380,0x1354)
    if mode!='bad-descriptor':put(0x338,'II',prog+0x400,0x2468)
    put(0x360,'QQ',0xaabbccddeeff1234,0xabcdef0123456789)
    # Real wrappers preserving LR/TOC and argument registers.
    def wrap(off,slot):
        w=[0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,
           0x3d600002,0x816b0000|slot,0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,
           0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020]
        put(off,f'{len(w)}I',*w)
    wrap(0xb00,0x3000);wrap(0xb40,0x3004)
    def mr(dst,src):return (31<<26)|(src<<21)|(dst<<16)|(src<<11)|(444<<1)
    def branch(origin,target,link=False):return 0x48000000|((target-origin)&0x03fffffc)|int(link)
    # Actual CRT-side import copies the pristine PT_TLS data; no r13 patch.
    w=[mr(3,7),mr(4,8),mr(5,9),mr(6,10)]
    if mode=='bad-tls-args':w.append(0x38c60004)
    w.append(branch(0x380+len(w)*4,0x300,True))
    w += [0x3c600002,0x60633060,branch(0x380+(len(w)+2)*4,0x340,True),
          0x2c230000,0x40820000,0x3d000002,0x61083060,0xe9080000,0x2c280001,0x40820000]
    fail_jumps=[i for i,x in enumerate(w) if x==0x40820000]
    w.append(branch(0x380+len(w)*4,0))
    fail=len(w);w += [0]
    for i in fail_jumps:w[i]=0x40820000|((fail-i)*4)
    put(0xb80,f'{len(w)}I',*w)
    # Worker receives distinct r3 and r13. Real identity import must return
    # the exact ID returned to the parent by create.
    w=[mr(14,3),0x3c600002,0x60633068]
    w += [branch(0x400+len(w)*4,0x340,True),0x2c230000,0x40820000,
          0x3d000002,0x61083068,0xe9080000,0x3d200100,0x61290002,0x7d084a78,
          0x2c280000,0x40820000,mr(3,14)]
    fail_jumps=[i for i,x in enumerate(w) if x==0x40820000]
    w.append(branch(0x400+len(w)*4,0x180))
    fail=len(w);w += [0]
    for i in fail_jumps:w[i]=0x40820000|((fail-i)*4)
    put(0xc00,f'{len(w)}I',*w)
    if mode=='worker-unsupported':
        put(0x980+51*4,'II',0x39600055,0x44000002)
    if mode=='join-bad-output':
        # Replace main's join output pointer low half, make unaligned.
        # Locate unique ori r4,r4,0x3028 in main body.
        at=b.find(bytes.fromhex('60843028'),0x800,0x900);assert at!=-1
        put(at,'I',0x60843029)
    return bytes(b)

def main():
    import argparse
    from pathlib import Path
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path)
    p.add_argument("--mode",choices=("normal","bad-descriptor","detached","worker-fault","worker-unsupported","bad-tls","bad-tls-args","join-bad-output"),default="normal")
    a=p.parse_args()
    a.output.write_bytes(image(a.mode))

if __name__=="__main__":
    main()
