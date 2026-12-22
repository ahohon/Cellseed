"""Verify two hash-pinned, unmodified public ELF files in the opt-in CELL page profile."""
from pathlib import Path
import argparse,hashlib,subprocess,tempfile
def verify(exe,probe,basic,primitives):
    exe,probe=exe.resolve(strict=True),probe.resolve(strict=True)
    for name,src,size,sha,n,pc,opcode,reason,calls,imports in (
        ('basic.ppu.elf',basic,89100,'0151db76af99c9c90973f34c92ec38fb079307c0fb2c2a205b3ec3bf78396b4d',
         4158,'0x10af0','0x44000002','unhandled-syscall',22,12),
        ('primitives.ppu.elf',primitives,196632,'ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b',
         3917,'0x1ff0008','0x44000002','unhandled-import',23,31)):
        with src.open('rb') as f: data=f.read(size+1)
        if len(data)!=size or hashlib.sha256(data).hexdigest()!=sha:raise ValueError('not the pinned '+name)
        with tempfile.TemporaryDirectory() as td:
            sample=Path(td)/name;sample.write_bytes(data)
            r=subprocess.run([exe,'--lv2-cell-page',sample,'12000'],capture_output=True,text=True,timeout=10)
            is_basic=name=='basic.ppu.elf'
            expected=[f'prx.imports={imports} supported={10 if is_basic else 11}', f'stop={reason} pc={pc} opcode={opcode} retired={n}']
            if is_basic:expected+=[r'lv2.tty.channel=0 bytes=13 text="Hello World!\n"']
            expected.append(f'prx.calls={calls}')
            if not is_basic:
                expected+=['gcm.init=unimplemented out=0x30be0 cmd=0x10000 io_bytes=0x100000 io_ea=0x30100000',
                           'gcm.probe.out_writable=1 window32=1 io_ea_1m=1 io_size_1m=1 cmd_within_io=1 io_readable=1 io_writable=1']
            expected+=['prx.atexitspawn.descriptor='+('0x20080' if is_basic else '0x300b0'),
                       'prx.at_Exitspawn.descriptor='+('0x20078' if is_basic else '0x300a8')]
            if not is_basic:expected+=['prx.unhandled=cellGcmSys:0x15bae46b']
            expected+=['ppu.main_tls_initialized=1']
            if is_basic:expected+=['lv2.unhandled_id=988']
            if (r.returncode,r.stderr,r.stdout.splitlines())!=(1,'',expected):raise ValueError('CLI outcome mismatch: '+r.stderr+r.stdout)
            if not is_basic:
                pre=subprocess.run([exe,'--lv2-cell-page',sample,'3916'],capture_output=True,text=True,timeout=10)
                before=['prx.imports=31 supported=11','stop=budget pc=0x1ff0008 opcode=0x00000000 retired=3916',
                        'prx.calls=22','prx.atexitspawn.descriptor=0x300b0','prx.at_Exitspawn.descriptor=0x300a8','ppu.main_tls_initialized=1']
                if (pre.returncode,pre.stderr,pre.stdout.splitlines())!=(1,'',before):raise ValueError('unexpected pre-GCM state')
            subprocess.run([probe,sample,name],check=True,timeout=10)
            if sample.read_bytes()!=data:raise ValueError('local sample was modified')
def check_integer(exe,path):
    from verify_public_cpu_ram import run_one
    run_one(exe,path)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('emulator','probe','basic','primitives'):p.add_argument(key,type=Path)
    p.add_argument("--integer",type=Path)
    a=p.parse_args()
    try:
        verify(a.emulator,a.probe,a.basic,a.primitives)
        if a.integer is not None:check_integer(a.emulator,a.integer)
    except (OSError,ValueError,subprocess.SubprocessError) as e:p.exit(1,f'public-page test failed: {e}\n')
