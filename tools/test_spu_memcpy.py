#!/usr/bin/env python3
"""Offline guest check. All build tools come from trusted explicit local paths; no external inputs are shipped."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

def sha(b):
    return hashlib.sha256(b).hexdigest()

def verified(path,digest):
    with path.open('rb') as f:
        data=f.read(16385)
    if len(data)>16384 or sha(data)!=digest:
        raise SystemExit(f'Not the documented Newlib input: {path.name}')
    return data

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('source','header','compiler','assembler','linker','emulator','state-check'):
        p.add_argument('--'+name,required=True,type=lambda s:Path(s).resolve())
    mode=p.add_mutually_exclusive_group()
    mode.add_argument('--memmove',action='store_true',help='Use the pinned overlap-safe memmove program and oracle')
    mode.add_argument('--strcmp',action='store_true',help='Use the pinned unsigned-byte string comparison and oracle')
    args=p.parse_args()
    function='strcmp' if args.strcmp else 'memmove' if args.memmove else 'memcpy'
    profiles={
        'memcpy':('8d446ef6c0f02dff171391691bd4e856b4e479dcc553a532a2e48ec190f05be2','0x110','20489,2864434397,129,0',(
            (173,'401d3209aa97a5cf6907f6d9cfb74f445ee024ab3cfd51780199457ffdadd0dd',
             '57a2fa037dd3d20c6d1e1cc990b55a2dd3901da0555dc58fafd168271ea4c791'),
            (151,'05e12427d1e53be12a02bb4c14d907ac183b8f3978c28c0a06dde947bec6b17b',
             'd31d43d477b0af4d611424e837591827a1fc9d058f62ef6d795db5f503fe1d82'))),
        'memmove':('6c166cd2850a08eaf16997527af9ed582eabb060cc923502063604f21a9b0b23','0x110','12361,2864434397,129,0',(
            (229,'3f5cf285a02abf9268af8322c0ff9e26ffc7bf8f00b35014d722671c284d0025',
             'd40ecfc204bf51586987eefa5ddc7d846b2ef11512d1c418deb24df5dfc993ed'),
            (162,'e76916c3e3ea6997e7b30e24dd16f80a67e81d5043b44b430a35852ba0b0b803',
             '8eca3b65497f778b32d7a8f83f62ca8a0c893f3ac0af6fc83934a4b7c10fc816'))),
        'strcmp':('f35b65090a01b30adc3d3a057a604f50449b0994741522e58d924136117bbbad','0x10c','1,0,0,0',(
            (106,'f3c5f90bf98287ac719978c95a9d0846d4e8de1e976900f89009045b511c529c',
             'a9b634388af63610aa62e7101087e08f961a916146f31fc8ca3191ab8149f2b9'),
            (99,'932836b6c007309aa1f09e173c01a912ede2ec8fc540a4f850ab101698611145',
             'ac8216ff7b3ae026ec381d5e63fb6e760d90e0574d23c5ca259d726938ba1d03')))
    }
    source_hash,pc,registers,oracles=profiles[function]
    src=verified(args.source,source_hash)
    header=verified(args.header,'29f17e21f2d5176d2df4567b0626a15cb207d6bef23124a16045a2db8d3d47e1')
    caller=Path(__file__).resolve().parents[1]/f'tests/spu_{function}_caller.S'
    modes=(('O2',['-O2'],function+'.elf'),('Os',['-Os','-mno-safe-hints','-mno-branch-hints',
            '-fno-schedule-insns','-fno-schedule-insns2'],function+'-Os.elf'))
    cfile,assembly,obj=(function+ext for ext in ('.c','.s','.o'))
    with tempfile.TemporaryDirectory() as tmp:
        cwd=Path(tmp);(cwd/cfile).write_bytes(src);(cwd/'vec_literal.h').write_bytes(header)
        def run(*cmd,timeout=60):
            r=subprocess.run(cmd,cwd=cwd,stdin=subprocess.DEVNULL,capture_output=True,timeout=timeout)
            if r.returncode or r.stderr:
                raise SystemExit(f'{Path(cmd[0]).name} exit {r.returncode}: {r.stderr.decode(errors="replace")}')
            return r.stdout.decode('ascii')
        if run(args.compiler,'-dumpmachine').strip()!='spu' or run(args.compiler,'-dumpfullversion').strip()!='9.5.0':
            raise SystemExit('Not the documented GNU SPU GCC 9.5.0 compiler')
        run(args.assembler,'-o','caller.o',caller)
        for (name,flags,output),(retired,asm_hash,elf_hash) in zip(modes,oracles):
            run(args.compiler,*flags,'-ffreestanding','-fno-builtin','-I.','-S',cfile,'-o',assembly)
            if sha((cwd/assembly).read_bytes())!=asm_hash:raise SystemExit('Unexpected assembly: '+name)
            run(args.assembler,'-o',obj,assembly)
            run(args.linker,'-Ttext=0x100','-Tdata=0x3000','-e','_start','-o',output,'caller.o',obj)
            if sha((cwd/output).read_bytes())!=elf_hash:raise SystemExit('Unexpected linked ELF: '+name)
            out=run(args.emulator,'--spu-elf',output)
            if out.splitlines()!=[f'stop=stop-and-signal pc={pc} opcode=0x00002123 retired={retired} signal=8483',
                                   f'spu.r3={registers}']:
                raise SystemExit(f'Wrong CLI result for -{name}: {out}')
            print(f'-{name} / {output} sha256: {elf_hash}\n{out}',end='')
            print(run(args.state_check,output,*(['--memmove'] if args.memmove else []),timeout=240),end='')

if __name__=='__main__':main()
