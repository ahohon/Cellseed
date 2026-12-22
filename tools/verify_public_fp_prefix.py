#!/usr/bin/env python3
"""Check natural incomplete FP tests: exact prefix and defined output fields."""

import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile

from verify_public_cpu_open import unique, verify as verify_open

# All SHA-256 values refer to the unchanged public ps3autotests revision
# b5cff063354cbfaa8027621f39561e4a2a1543dc, or a declared projection of its expected bytes.
CASES = {
    'ppu_float_arithmetic': dict(
        elf=(167736,'d483aeb9e12e368afab9a871da4c362a39033b43d1485befb26f51ec276ce389',0x167f4,3712),
        stop='unsupported-instruction',pc=0x11a38,opcode=0xec000030,retired=64000734,
        writes=5,committed=327680,pending=60880,expected=875520,lines=6480,
        prefix=48000,prefix_sha='b839f85801e9ce73c669e20da6145df28b8cea5552a3864a6cb3f16c0f00547e',
        defined_sha='4679eb21765eac43fe81de00d4db8c06e81fc56ba069a06f171edec3feda5545',
    ),
    'ppu_float_conversion': dict(
        elf=(99328,'908a7ee895c627abe27982c93a9fbceea64993717d5b01010fe2d058dbdc7e82',0x147d4,3711),
        stop='model-limit',pc=0x10f40,opcode=0xd01f01d0,retired=1694778,
        writes=0,committed=0,pending=11312,expected=26880,lines=202,
        prefix=2240,prefix_sha='47ec9cc52870ce1c8ce454f8550b73bae515417d5c61a48c5411376e85ab2b6a',
        defined_sha='312d8b7e185914112dc1cd5b7fef7f7eb316dd952b7cb3fe428ff3169f011d85',
    ),
}
ROW=re.compile(rb'^(f\w+\.?)(.*?) -> ([0-9A-F]{16}) \[([0-9A-F]{8}) : ([0-9A-F]{8})\]\n$')


def defined_projection(name,data):
    """Retain the real result and status, except fields that are undefined.

    In the pinned C++ source PRINT reads 64 bits from a float (4 bytes) in
    single-precision loops. Retain the first 32 bits and discard the unrelated
    adjacent word. In FMULS overflow only, FR is unspecified by Power ISA
    v2.03, section 4.4.3; its deterministic simulator value remains zero.
    The parser preserves exact instruction name, arguments, CR, and all other
    FPSCR flags, and hashes the projected expected bytes, never rewrites guest output.
    """
    result=bytearray()
    for i,line in enumerate(data.splitlines(keepends=True)):
        m=ROW.fullmatch(line)
        if not m:
            raise ValueError(f'line {i}: invalid guest output layout')
        op,index,word,flags,cr=m.groups()
        flags=int(flags,16)
        single=(op.rstrip(b'.').endswith(b's') if name=='ppu_float_arithmetic' else i%80>=40)
        if single:
            word=word[:8]
        if name=='ppu_float_arithmetic' and op.rstrip(b'.')==b'fmuls' and flags&0x10000000:
            flags&=~0x40000
        result.extend(op+index+b' -> '+word+f' [{flags:08X} : '.encode()+cr+b']\n')
    return bytes(result)


def run_one(exe,source,observer):
    raw=source.read_bytes()
    sha=hashlib.sha256(raw).hexdigest()
    found=[(name,c) for name,c in CASES.items() if c['elf'][:2]==(len(raw),sha)]
    if len(found)!=1:
        raise ValueError('ELF is not pinned')
    name,c=found[0]
    with tempfile.TemporaryDirectory() as td:
        path=Path(td)/(name+'.ppu.elf')
        path.write_bytes(raw)

        def invoke(cmd,code):
            r=subprocess.run(cmd,cwd=td,capture_output=True,text=True,timeout=120)
            if r.returncode!=code or r.stderr or list(Path(td).iterdir())!=[path] or path.read_bytes()!=raw:
                raise ValueError('unexpected process/host state')
            return r.stdout.splitlines()

        def run(mode,budget):
            return invoke([exe,mode,path,str(budget)],1)

        verify_open(name,c['elf'],lambda b:run('--lv2-cell-page',b))
        budget=150_000_000
        mode='--lv2-cell-page-ramfs'
        lines=run(mode,budget)
        stop=f"stop={c['stop']} pc={c['pc']:#x} opcode={c['opcode']:#010x} retired={c['retired']}"
        status=(f"lv2.ramfs.path=/app_home/output.txt exists=1 open=1 bytes={c['committed']} opens=1 writes={c['writes']} closes=0")
        dump=unique(lines,'lv2.ramfs.data_hex=')
        if unique(lines,'stop=')!=stop or unique(lines,'lv2.ramfs.path=')!=status or 'ppu.main_tls_initialized=1' not in lines:
            raise ValueError('unexpected CPU or RAMFS state')
        if any(s.startswith(('lv2.exit_status=','lv2.tty.channel=','lv2.unhandled_id=')) for s in lines):
            raise ValueError('unexpected guest exit, TTY or syscall')
        summary=[x for x in lines if x!=dump]
        if run(mode+'-summary',budget)!=summary:
            raise ValueError('summary changed CPU state')
        # Failed unsupported/model-limit instructions were not retired.
        before=f"stop=budget pc={c['pc']:#x} opcode=0x00000000 retired={c['retired']}"
        if run(mode+'-summary',c['retired'])!=[before if x==stop else x for x in summary]:
            raise ValueError('stop boundary differs')
        observed=invoke([observer,path.name],0)
        if observed[:3]!=[' '.join(x for x in stop.split() if not x.startswith('opcode=')),status,dump]:
            raise ValueError('observer split run differs')
        committed=bytes.fromhex(dump.partition('=')[2])
        pending=bytes.fromhex(unique(observed,'pending_hex=').partition('=')[2])
        actual=committed+pending
        if len(committed)!=c['committed'] or len(pending)!=c['pending'] or actual.count(b'\n')!=c['lines']:
            raise ValueError('unexpected observed prefix length')
        digest=lambda data:hashlib.sha256(data).hexdigest()
        if digest(actual[:c['prefix']])!=c['prefix_sha'] or digest(defined_projection(name,actual))!=c['defined_sha']:
            raise ValueError('raw prefix or defined-field projection does not match pinned expected')
        print(f"{name}: {c['stop']} at {c['pc']:#x}, {c['retired']} instructions; "
              f"{len(committed)} RAMFS + {len(pending)} pending of {c['expected']} expected bytes; "
              f"{c['prefix']} exact leading bytes and {c['lines']} defined-field rows match; no guest exit")


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator',type=Path)
    p.add_argument('elf',type=Path,nargs='+')
    p.add_argument('--observer',type=Path)
    a=p.parse_args()
    try:
        exe=a.emulator.resolve(strict=True)
        obs=(a.observer or exe.with_name('inspect_cpu_output'+exe.suffix)).resolve(strict=True)
        for e in a.elf:
            run_one(exe,e,obs)
    except (OSError,ValueError,subprocess.SubprocessError) as e:
        p.exit(1,f'public FP prefix: {e}\n')
