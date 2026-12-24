#!/usr/bin/env python3
"""Pinned public plaintext SPU images, explicit image-only preflight (no CPU)."""
import argparse
import hashlib
import subprocess
from pathlib import Path

SAMPLES=(
    ('spu_alu.spu.elf','c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f',0xd0,122932,True),
    ('spu_fpu.spu.elf','3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8',0xf0,30260,True),
    ('spuparallel-spu.elf','b4a2105edc1493f6e5e8d28202cf0ddab26c7aaf5006e971f30c706925ee6cb3',0x2d8,6183,False),
)

def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('emulator',type=Path);p.add_argument('fixtures',type=Path);a=p.parse_args()
    exe=a.emulator.resolve(strict=True);directory=a.fixtures.resolve(strict=True)
    for name,pin,entry,size,legacy in SAMPLES:
        f=directory/name;assert sha(f)==pin and f.stat().st_size==size,(name,'identity mismatch')
        for profile in ('spu','spu-legacy-name'):
            r=subprocess.run([exe,'--elf-preflight-'+profile,f],capture_output=True,text=True,timeout=30)
            rejected=legacy and profile=='spu';status='rejected' if rejected else 'validated-image-only'
            out=f'preflight.profile={profile} stage=elf-image status={status} guest_started=0 retired=0\n'
            if rejected:expected=(1,out,'spu-elf: unsupported section type or attributes (index 18)\n')
            else:expected=(0,out+f'preflight.entry=0x{entry:x} file_bytes={size} local_store_bytes=262144\n','')
            assert (r.returncode,r.stdout,r.stderr)==expected,(name,profile,r.returncode,r.stdout,r.stderr)
            assert sha(f)==pin,(name,'fixture changed')
            print(name,profile,status,'guest_started=0 retired=0')
    print('PASS 6/6 exact pinned SPU image-only results (4 accepted, 2 explicit strict refusals); no execution')

if __name__=='__main__':main()
