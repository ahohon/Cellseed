#!/usr/bin/env python3
"""Offline, opt-in. Test known SPU setjmp source with an existing trusted GNU spu-as/ld.
No downloads, SDK, third-party source or compiled external fixture are included."""
import argparse,hashlib,subprocess,tempfile
from pathlib import Path
P=argparse.ArgumentParser(description=__doc__)
for name in ('source','assembler','linker','emulator','state-check','longjmp-check'):
    P.add_argument('--'+name,required=True,type=lambda s:Path(s).resolve())
args=P.parse_args()
pinned='ba27ec9821bd83105f96a1197ed795ee5f2c9877a0adb5aa9c81e5322e4d0ac0'
b=args.source.read_bytes()
if hashlib.sha256(b).hexdigest()!=pinned:
    raise SystemExit('Not the expected newlib/libc/machine/spu/setjmp.S; no test run.')
caller=Path(__file__).resolve().parents[1]/'tests/spu_newlib_caller.S'
with tempfile.TemporaryDirectory() as tmp:
    wd=Path(tmp);(wd/'independent.S').write_bytes(b)
    def cmd(a,expected=0):
        r=subprocess.run(a,cwd=wd,stdin=subprocess.DEVNULL,capture_output=True,timeout=30)
        if r.returncode!=expected or r.stderr:
            raise SystemExit(f'Unexpected code {r.returncode} or stderr: {r.stderr.decode(errors="replace")}')
        return r.stdout.decode('ascii')
    cmd([args.assembler,'-o','setjmp.o','independent.S'])
    cmd([args.assembler,'-o','caller.o',caller])
    cmd([args.linker,'-Ttext=0x100','-e','_start','-o','newlib-probe.elf','caller.o','setjmp.o'])
    out=cmd([args.emulator,'--spu-elf','newlib-probe.elf'])
    if out.splitlines()!=['stop=stop-and-signal pc=0x12c opcode=0x00002123 retired=120 signal=8483','spu.r3=288,0,0,0']:
        raise SystemExit('Unexpected external call/return oracle: '+out)
    print(out,end='');print(cmd([args.state_check,'newlib-probe.elf']),end='')
    print('setjmp-only probe sha256: '+hashlib.sha256((wd/'newlib-probe.elf').read_bytes()).hexdigest())
    # Proper paired longjmp: no invalid environment, no direct entry with registers unset.
    cmd([args.assembler,'-o','caller.o',caller.with_name('spu_longjmp_caller.S')])
    cmd([args.linker,'-Ttext=0x100','-Tdata=0x2700','-e','_start','-o','longjmp-pair.elf','caller.o','setjmp.o'])
    pair=cmd([args.emulator,'--spu-elf','longjmp-pair.elf'])
    if pair.splitlines()!=['stop=stop-and-signal pc=0x1e4 opcode=0x00002123 retired=172 signal=8483',
                           'spu.r3=37,1,4294967283,2147483648']:
        raise SystemExit('Unexpected external longjmp output: '+pair)
    print(pair,end='');print(cmd([args.longjmp_check,'longjmp-pair.elf']),end='')
    print('longjmp-pair.elf sha256: '+hashlib.sha256((wd/'longjmp-pair.elf').read_bytes()).hexdigest())
