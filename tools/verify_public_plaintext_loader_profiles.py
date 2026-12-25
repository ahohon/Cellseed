#!/usr/bin/env python3
"""Pinned open plaintext ELF image/entry matrix, no commercial images or extraction."""
import argparse
import hashlib
import subprocess
from pathlib import Path

# Previously verified public source provenance is detailed in docs/CELL-PROCESS-PREFLIGHT.md.
PPU=(
 ('sys_event_flag.ppu.elf','f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4','cell','1022c','280a8','203a4',132,None),
 ('sys_semaphore.ppu.elf','d40bcfc1d19fb7140b367f48ba319b0fbf96c7b6469bc85bd42e41900aec04c7','cell','1022c','280a0','2033c',132,None),
 ('static1.elf','1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c','cell-legacy-param','1022c','380f8','3049c',132,'version=0x330000 sdk=0x400001 priority=1001 stack=65536 malloc_page=1048576'),
 ('rsxtimestamp.elf','a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4','cell-sparse','103f4','103f4','565b0',1920,None),
 ('rsxtest.elf','b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b','cell-sparse-psl1ght-param','103f4','103f4','791a0',1920,'version=0x9000 sdk=0x192001 priority=1001 stack=1048576 malloc_page=1048576'),
 ('sputhread.elf','b15c035f167aa0a8c1a1fffc0e662b657e4ea754ba0dad80dd2c5f0bc9d21243','cell-sparse','103f4','103f4','42d00',1920,None),
 ('spuparallel.elf','31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394','cell-sparse','103f4','103f4','42de0',1920,None),
 ('spurs.elf','a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6','cell-sparse-psl1ght-param','103f4','103f4','43d08',1920,'version=0x9000 sdk=0x192001 priority=1001 stack=65536 malloc_page=1048576'),
)
SPU=(
 ('spu_alu.spu.elf','c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f','unsupported-instruction pc=0x16d30 opcode=0x01e00e82 retired=163',True),
 ('spu_fpu.spu.elf','3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8','unsupported-instruction pc=0x4170 opcode=0x01e00e82 retired=254',True),
 ('spuparallel-spu.elf','b4a2105edc1493f6e5e8d28202cf0ddab26c7aaf5006e971f30c706925ee6cb3','channel-fault pc=0xb0 opcode=0x21a00804 retired=149 channel=16',False),
)

def sha(file):return hashlib.sha256(file.read_bytes()).hexdigest()
def run(exe,path,mode,budget=None):
    before=sha(path);args=[str(exe),mode,str(path)]
    if budget is not None:args.append(str(budget))
    result=subprocess.run(args,capture_output=True,text=True,timeout=30)
    assert sha(path)==before,'fixture changed'
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator',type=Path)
    p.add_argument('fixtures',type=Path)
    pins={row[0]:row[1] for row in PPU+SPU}
    p.add_argument('--only',action='append',choices=tuple(pins),metavar='FIXTURE',
                   help='verify an explicit named subset (repeatable); missing/mismatched selections fail')
    a=p.parse_args();exe=a.emulator.resolve(strict=True);directory=a.fixtures.resolve(strict=True)
    if a.only is not None and len(set(a.only))!=len(a.only):
        p.error('duplicate --only fixture')
    selected=set(a.only) if a.only is not None else set(pins)
    # Validate every selected name before running any guest. Unselected files
    # are not inferred from directory contents and cannot silently become tests.
    for name,pin in pins.items():
        if name not in selected:continue
        f=directory/name
        if not f.is_file():raise SystemExit(f'missing selected fixture: {name}')
        if sha(f)!=pin:raise SystemExit(f'{name}: identity mismatch')
    for name,pin,profile,entry,toc,tls,memsz,param in PPU:
        if name not in selected:continue
        f=directory/name;assert sha(f)==pin,(name,'identity mismatch')
        r=run(exe,f,'--elf-preflight-'+profile)
        status=f'preflight.profile={profile} stage=elf-image status=validated-image-only guest_started=0 retired=0'
        expected=f'preflight.entry=0x{entry} toc=0x{toc} tls_va=0x{tls} tls_filesz=0 tls_memsz={memsz} sparse_image={int("sparse" in profile)}'
        lines=[status,expected]+(['preflight.process.'+param] if param else [])
        assert (r.returncode,r.stdout.splitlines(),r.stderr)==(0,lines,''),(name,r.stdout,r.stderr)
        print(name,profile,'validated-image-only',expected)
    for name,pin,stop,legacy in SPU:
        if name not in selected:continue
        f=directory/name;assert sha(f)==pin,(name,'identity mismatch')
        r=run(exe,f,'--spu-elf',100000)
        if legacy:
            assert (r.returncode,r.stdout,r.stderr)==(1,'','spu-elf: unsupported section type or attributes (index 18)\n'),(name,r.stdout,r.stderr)
        else:assert r.returncode==1 and 'stop='+stop in r.stdout.splitlines() and not r.stderr,(name,r.stdout,r.stderr)
        r=run(exe,f,'--spu-elf-legacy-name',100000)
        assert r.returncode==1 and 'stop='+stop in r.stdout.splitlines() and not r.stderr,(name,r.stdout,r.stderr)
        print(name,'strict note refusal' if legacy else 'strict ELF entry accepted','legacy profile natural stop',stop)
    for name,mode,budget,natural in (
        ('sys_event_flag.ppu.elf','--lv2-cell-page-ramfs-summary',200000,'stop=unhandled-syscall pc=0x1b1b8 opcode=0x44000002 retired=2713'),
        ('sys_semaphore.ppu.elf','--lv2-cell-page-ramfs-summary',200000,'stop=unhandled-syscall pc=0x1ad58 opcode=0x44000002 retired=2717'),
        ('rsxtimestamp.elf','--lv2-cell-sparse-startup-082',100000,'stop=unhandled-syscall pc=0x20e2c opcode=0x44000002 retired=1535'),
    ):
        if name not in selected:continue
        r=run(exe,directory/name,mode,budget);assert r.returncode==1 and natural in r.stdout.splitlines() and not r.stderr,(name,r.stdout,r.stderr)
        print(name,'existing explicitly selected execution',natural)
    for name,expected in (('static1.elf','unsupported CELL_LV2 primary process parameters'),('rsxtest.elf','invalid PT_LOAD file or guest memory range'),('spurs.elf','invalid PT_LOAD file or guest memory range')):
        if name not in selected:continue
        r=run(exe,directory/name,'--lv2-cell-page-ramfs-summary',100000)
        assert (r.returncode,r.stdout,r.stderr)==(1,'',expected+'\n'),(name,r.stdout,r.stderr)
        print(name,'ordinary launch remains rejected before execution:',expected)
    if a.only is None:
        print('PASS 8/8 pinned open PPC64 images in explicit formats, 3/3 SPU diagnostics, ordinary launch defaults unchanged; no game or physical execution claim')
    else:
        ppu_count=sum(row[0] in selected for row in PPU)
        spu_count=sum(row[0] in selected for row in SPU)
        print(f'PASS SELECTED ONLY {len(selected)}/{len(pins)} fixtures: {ppu_count}/8 PPC64 images, '
              f'{spu_count}/3 SPU diagnostics; no full-matrix, game or physical execution claim')
if __name__=='__main__':main()
