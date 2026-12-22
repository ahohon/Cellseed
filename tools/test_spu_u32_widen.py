#!/usr/bin/env python3
"""Offline. Check an untouched GCC SPU runtime arithmetic source and a separate one-line C cast."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('source','compiler','assembler','linker','emulator','state-check'):
        p.add_argument('--'+k,required=True,type=lambda x:Path(x).resolve())
    args=p.parse_args()
    with args.source.open('rb') as f:src=f.read(8193)
    if len(src)>8192 or sha256(src).hexdigest()!='554268ece4412ed9308d45f4d74297ee100a8203b50808d88f8074e6d35a77b1':
        raise SystemExit('Not the documented GCC float_unssidf.c')
    tests=Path(__file__).resolve().parents[1]/'tests'
    # Filenames and arguments are fixed in the project; never execute commands from input metadata.
    normal=['-O2'];small=['-Os','-mno-safe-hints','-mno-branch-hints','-fno-schedule-insns','-fno-schedule-insns2']
    profiles=[
        ('widen',normal,'float_unssidf.c','caller.o',16,'f996b15e553a95e962c14c95115e891acc6dbb46e6e08e7ede8653950978a390',
         '0b59d8c2ebc4bc1d8d28ba85ddf7234f969fc5b80961b884b8a464e60bbd62b4'),
        ('widen-Os',small,'float_unssidf.c','caller.o',15,'19fc7c9a067474b14445839b745bd298741e271e0ad6766611583e7dcf525d5d',
         '1c84f78aa39d6252f72ec018b038aa23604b1c0834730c7ef0f41b7781af7135'),
        ('user-cast',normal,'user-cast.c','cast-caller.o',16,'e12ad93667c9f74def9e934594673eebc53b55a9591435bfc5f2ebf93fb2f643',
         '29d67a1b2f158b863e34910d6ddd6ccb93a146bad1def38e32a28e4edbec1fea'),
    ]
    with tempfile.TemporaryDirectory() as tmp:
        wd=Path(tmp);(wd/'float_unssidf.c').write_bytes(src)
        (wd/'user-cast.c').write_bytes((tests/'spu_u32_cast.c').read_bytes())
        def run(*cmd,timeout=60):
            r=subprocess.run(cmd,cwd=wd,stdin=subprocess.DEVNULL,capture_output=True,timeout=timeout)
            if r.returncode or r.stderr:
                raise SystemExit(f'{Path(cmd[0]).name} exit {r.returncode}: {r.stderr.decode(errors="replace")}')
            return r.stdout.decode('ascii')
        if run(args.compiler,'-dumpmachine').strip()!='spu' or run(args.compiler,'-dumpfullversion').strip()!='9.5.0':
            raise SystemExit('Not documented GNU SPU GCC 9.5.0')
        call=tests/'spu_u32_widen_caller.S'
        run(args.assembler,'-o','caller.o',call)
        run(args.assembler,'--defsym','CELLSEED_CAST=1','-o','cast-caller.o',call)
        for base,flags,cfile,caller,retired,asm_sha,elf_sha in profiles:
            asm=base+'.s';obj=base+'.o';elf=base+'.elf'
            run(args.compiler,*flags,'-ffreestanding','-fno-builtin','-S',cfile,'-o',asm)
            if sha256((wd/asm).read_bytes()).hexdigest()!=asm_sha:raise SystemExit('Unexpected assembly: '+asm)
            run(args.assembler,'-o',obj,asm)
            run(args.linker,'-Ttext=0x100','-Tdata=0x3000','-e','_start','-o',elf,caller,obj)
            if sha256((wd/elf).read_bytes()).hexdigest()!=elf_sha:raise SystemExit('Unexpected guest: '+elf)
            out=run(args.emulator,'--spu-elf',elf)
            if out.splitlines()!=[f'stop=stop-and-signal pc=0x10c opcode=0x00002123 retired={retired} signal=8483',
                                   'spu.r3=1106247679,4292870144,1105199104,2097152']:
                raise SystemExit('Unexpected guest CLI return: '+out)
            print(f'{elf} sha256: {elf_sha}\n{out}',end='')
            print(run(args.state_check,elf,timeout=240),end='')
if __name__=='__main__':main()
