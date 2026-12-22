#!/usr/bin/env python3
"""Offline development test. Takes explicitly trusted local tools; source is immutable by hash.
Uses no game, firmware, SDK libraries, remote access or commands from source metadata."""
import argparse,hashlib,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
for name in ('source','compiler','assembler','linker','emulator','state-check'):
    p.add_argument('--'+name,required=True,type=lambda s:Path(s).resolve())
p.add_argument('--strlen',action='store_true',help='Use the pinned vector strlen input and oracle')
args=p.parse_args()
function='strlen' if args.strlen else 'memset'
source_sha=('e7c6b3249a989256cd206ce9de1eaaf030ddbb8fa6b902c71df241d04b1ff1ec' if args.strlen else
            'd93bf0f5957bc5fc21009694c671d7d1760917f6741be6d7ddd31ecc0d62ba00')
with args.source.open('rb') as f: b=f.read(16385)
if len(b)>16384 or hashlib.sha256(b).hexdigest()!=source_sha:
    raise SystemExit('Not the expected original Newlib SPU '+function+'.c')
caller=Path(__file__).resolve().parents[1]/f'tests/spu_{function}_caller.S'
with tempfile.TemporaryDirectory() as tmp:
    wd=Path(tmp);cfile,assembly,obj=(function+ext for ext in ('.c','.s','.o'));(wd/cfile).write_bytes(b)
    def cmd(a):
        ret=subprocess.run(a,cwd=wd,stdin=subprocess.DEVNULL,timeout=60,capture_output=True)
        if ret.returncode or ret.stderr:raise SystemExit(f'Unexpected code {ret.returncode} or stderr: {ret.stderr.decode(errors="replace")}')
        return ret.stdout.decode('ascii')
    if cmd([args.compiler,'-dumpmachine']).strip()!='spu' or cmd([args.compiler,'-dumpfullversion']).strip()!='9.5.0':
        raise SystemExit('This fixed-oracle test expects the documented GNU SPU GCC 9.5.0 build')
    flags={
        'Os':['-Os','-ffreestanding','-fno-builtin','-mno-branch-hints','-mno-safe-hints',
              '-fno-schedule-insns','-fno-schedule-insns2'],
        'O2':['-O2','-ffreestanding','-fno-builtin'],
    }
    profiles={
        'memset':[
            ('Os','memset-probe.elf','9924b2ee77965a2f1a247554db8a77821bf335475d9b4189658866a5e02cc6e4',
             'ac3369ac39eb379f94822338349976d38045418d07dc800dd279eb511a91cd11',59),
            ('O2','memset-O2.elf','0bff1f641e40c533864ba42a43ae9d76dcea83749983debffc9ed478e07fdc33',
             '14ded795097da79da86f528015e37701e283ddbec62540f4f1ee66327afce882',170),
        ],
        'strlen':[
            ('Os','strlen-Os.elf','4f929d7fdb9637e4362f2e6a43005ae1bd935daa7fa2df507a21b3afc9a3d852',
             'dc8a8d3cfce42a78ed44335d868e9cdde4b9f445db607d3627a513987c2d5f9d',70),
            ('O2','strlen.elf','b16e1ec4bd5a7fa4d26a414e86456293098c89cc84fd93196f8c0d6f51f63bc2',
             'e012ccb2d81b3f8d87366de7d5a8e8a5a29f5bce048a6d9ffe7854246fb6cc82',65),
        ],
    }
    pc='0x108' if args.strlen else '0x110'
    regs='spu.r3=81,83,95,96' if args.strlen else 'spu.r3=20485,2864434397,129,0'
    cmd([args.assembler,'-o','caller.o',caller])
    for name,output,asm_sha,elf_sha,retired in profiles[function]:
        cmd([args.compiler,*flags[name],'-S',cfile,'-o',assembly])
        if hashlib.sha256((wd/assembly).read_bytes()).hexdigest()!=asm_sha:
            raise SystemExit(f'{name} compiler output differs from validated assembly; no execution')
        cmd([args.assembler,'-o',obj,assembly])
        cmd([args.linker,'-Ttext=0x100','-Tdata=0x3000','-e','_start','-o',output,'caller.o',obj])
        if hashlib.sha256((wd/output).read_bytes()).hexdigest()!=elf_sha:
            raise SystemExit(f'{name} link output differs from pinned external ELF')
        answer=cmd([args.emulator,'--spu-elf',output])
        if answer.splitlines()!=[f'stop=stop-and-signal pc={pc} opcode=0x00002123 retired={retired} signal=8483',
                                 regs]:
            raise SystemExit(f'Unexpected {name} {function} default progress')
        print(f'{name} / {output} sha256: {elf_sha}')
        print(answer,end='')
        print(cmd([args.state_check,output]),end='')
