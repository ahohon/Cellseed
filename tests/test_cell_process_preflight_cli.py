#!/usr/bin/env python3
"""Image-only CLI profile tests, using only independently authored plaintext ELF."""
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

LEGACY='cell-legacy-param'
PSL='cell-sparse-psl1ght-param'

def fixture(sparse, record=True):
    p=bytearray(0x40004 if sparse else 0x20080)
    p[:16]=b'\x7fELF\x02\x02\x01\x66'.ljust(16,b'\0')
    entry=0x10000000 if sparse else 0x20000
    ph=[(1,5,0x10000,0x10000,0x10000,8,8,0x10000),
        (1,6,0x20000,0x20000,0x20000,128,128,0x10000)]
    if sparse:
        ph.extend(((1,0x00400004,0x30000,0x10000000,0x10000000,8,16,0x10000),
                   (1,0x00600006,0x40000,0x10010000,0x10010000,4,32,0x10000)))
    ph.append((7,4,0x20060,0x20060,0x20060,0,16,8))
    size=32 if sparse else 40
    ph.append((0x60000001,0,0x20020,0x20020,0x20020,size,size,8) if record else (0x60000001,0,0,0,0,0,0,8 if sparse else 1))
    struct.pack_into('>HHIQQQIHHHHHH',p,16,2,21,1,entry,64,0,0,64,56,len(ph),0,0,0)
    for i,rec in enumerate(ph):struct.pack_into('>IIQQQQQQ',p,64+56*i,*rec)
    struct.pack_into('>II',p,0x10000,0x3860002a,0x44000002)
    struct.pack_into('>II',p,0x30000 if sparse else 0x20000,0x10000,0x20000)
    if sparse:struct.pack_into('>I',p,0x40000,0x12345678)
    if record:
        if sparse:struct.pack_into('>8I',p,0x20020,32,0x13bcc5f6,0x9000,0x192001,1001,0x100000,0x100000,0)
        else:struct.pack_into('>10I',p,0x20020,36,0x13bcc5f6,0x330000,0x400001,1001,0x10000,0x100000,0,0,0)
    return bytes(p)

class ProcessPreflight(unittest.TestCase):
    def run_image(self, profile, data, *extra):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'owned image.bin';path.write_bytes(data)
            result=subprocess.run([BIN,'--elf-preflight-'+profile,path,*extra],cwd=tmp,text=True,capture_output=True,timeout=10)
            self.assertEqual(path.read_bytes(),data)
            # Compare names within the same temporary directory, independent of MSYS2 separators.
            self.assertEqual([child.name for child in Path(tmp).iterdir()],[path.name])
            return result
    def status(self,profile,status):return f'preflight.profile={profile} stage=elf-image status={status} guest_started=0 retired=0\n'
    def reject(self,profile,data,why):
        r=self.run_image(profile,data)
        self.assertEqual((r.returncode,r.stdout,r.stderr),(1,self.status(profile,'rejected'),why+'\n'))
    def test_explicit_profiles(self):
        for profile,sparse,version,sdk,stack in ((LEGACY,False,'330000','400001',65536),(PSL,True,'9000','192001',1048576)):
            with self.subTest(profile=profile):
                b=fixture(sparse);r=self.run_image(profile,b)
                self.assertEqual((r.returncode,r.stdout,r.stderr),(0,self.status(profile,'validated-image-only')+
                    f'preflight.entry=0x10000 toc=0x20000 tls_va=0x20060 tls_filesz=0 tls_memsz=16 sparse_image={int(sparse)}\n'+
                    f'preflight.process.version=0x{version} sdk=0x{sdk} priority=1001 stack={stack} malloc_page=1048576\n',''))
                self.reject('cell-sparse' if sparse else 'cell',b,'unsupported CELL_LV2 primary process parameters')
                self.reject(profile,fixture(sparse,False),'missing validated CELL_LV2 process parameters')
                self.reject(profile,b'SCE\0\x00\x01','SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started')
                self.reject(profile,b'\x7fELF','incomplete or unsupported ELF64 header; guest not started')
                r=self.run_image(profile,b,'1');self.assertEqual((r.returncode,r.stdout),(2,''));self.assertIn('validate image only; no guest execution',r.stderr)
                # ordinary launch never gains these explicit process annotations or executes fixture.
                with tempfile.TemporaryDirectory() as tmp:
                    p=Path(tmp)/'owned.elf';p.write_bytes(b)
                    q=subprocess.run([BIN,'--lv2-cell-page-ramfs-summary',p,'100'],capture_output=True,text=True,timeout=10)
                    self.assertEqual((q.returncode,q.stdout),(1,''))
                    self.assertIn('invalid PT_LOAD file or guest memory range' if sparse else 'unsupported CELL_LV2 primary process parameters',q.stderr)
    def test_reject_mutated_process_records(self):
        for profile,sparse in ((LEGACY,False),(PSL,True)):
            base=fixture(sparse);off=0x20020;ph=64+(5 if sparse else 3)*56
            process_error='unsupported CELL_LV2 PSL1GHT process record' if sparse else 'unsupported CELL_LV2 explicit process record'
            for i,(at,fmt,val,error) in enumerate(((off,'>I',0,process_error),(off+4,'>I',0,process_error),
                    (off+8,'>I',0,process_error),(off+12,'>I',0,process_error),(off+16,'>I',3072,process_error),
                    (off+20,'>I',0x20000,process_error),(off+24,'>I',0x200000,process_error),(off+28,'>I',1,process_error),
                    (ph+4,'>I',1,'unsupported CELL_LV2 primary process parameters'),(ph+48,'>Q',4,'unsupported CELL_LV2 primary process parameters'),
                    (ph+32,'>Q',31,'unsupported CELL_LV2 primary process parameters'))):
                with self.subTest(profile=profile,case=i):
                    b=bytearray(base);struct.pack_into(fmt,b,at,val);self.reject(profile,bytes(b),error)
        # Cross-profile process record selection never guesses or falls back.
        self.reject(PSL,fixture(False),'unsupported CELL_LV2 primary process parameters')
        self.reject(LEGACY,fixture(True),'invalid PT_LOAD file or guest memory range')

if __name__=='__main__':
    BIN=Path(sys.argv.pop(1)).resolve();unittest.main()
