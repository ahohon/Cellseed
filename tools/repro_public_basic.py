#!/usr/bin/env python3
"""Reproduce a known *loader stop*, not a passing homebrew. Never downloads files."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

SHA = '0151db76af99c9c90973f34c92ec38fb079307c0fb2c2a205b3ec3bf78396b4d'
SIZE = 89100
MODE = '--lv2-imports-v1'

def check(exe, elf, expected, mode=MODE):
    p = subprocess.run([exe.resolve(),mode,elf.resolve(),'10000'],capture_output=True,text=True,timeout=10)
    observed = p.stderr.strip()
    if (p.returncode,p.stdout,observed) != (1,'',expected):
        raise SystemExit(f'Known result has changed; inspect it rather than claiming success.\n'
                         f'exit={p.returncode}\nstdout={p.stdout}\nstderr={p.stderr}')
    return {'process_exit':p.returncode, 'stderr':observed}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--emulator',type=Path,required=True)
    p.add_argument('--baseline',type=Path,help='optional unmodified 0.10 CLI')
    p.add_argument('elf',type=Path,help='local pinned plaintext basic.ppu.elf from ps3autotests')
    a=p.parse_args()
    with a.elf.open('rb') as f:
        data=f.read(SIZE+1)
    if len(data)!=SIZE or not data.startswith(b'\x7fELF') or hashlib.sha256(data).hexdigest()!=SHA:
        raise SystemExit('Not the documented public plaintext ELF; no execution attempted.')
    report={'source':'RPCS3/ps3autotests:tests/cpu/basic/basic.ppu.elf',
            'revision':'b5cff063354cbfaa8027621f39561e4a2a1543dc','sha256':SHA,'mode':MODE}
    if a.baseline: report['baseline']=check(a.baseline,a.elf,'invalid PT_LOAD alignment')
    report['current']=check(a.emulator,a.elf,'PT_TLS thread-local storage is not supported: phdr=5 filesz=0 memsz=4')
    mode='--lv2-cell-thread'
    run=subprocess.run([a.emulator.resolve(),mode,a.elf.resolve(),'12000'],
                       capture_output=True,text=True,timeout=10)
    expected=['prx.imports=12 supported=10',
              'stop=unhandled-syscall pc=0x10af0 opcode=0x44000002 retired=10937',
              r'lv2.tty.channel=0 bytes=13 text="Hello World!\n"','prx.calls=58','prx.atexitspawn.descriptor=0x20080','prx.at_Exitspawn.descriptor=0x20078','ppu.main_tls_initialized=1','lv2.unhandled_id=988']
    if (run.returncode,run.stderr,run.stdout.splitlines())!=(1,'',expected):
        raise SystemExit(f'Known result has changed. exit={run.returncode}\n{run.stdout}\n{run.stderr}')
    report['cell_thread']={'mode':mode,'process_exit':run.returncode,'stdout':expected}
    observed=[]
    for budget,pc,calls in ((30,0x187e8,0),(38,0x1ff0068,0),(39,0x1ff006c,1),(40,0x103a8,1),
                            (79,0x17578,1),(104,0x18788,1),(112,0x1ff0038,1),(113,0x1ff003c,2),(2653,0x10630,14),(2654,0x10634,14),(2660,0x10ef8,14)):
        step=subprocess.run([a.emulator.resolve(),mode,a.elf.resolve(),str(budget)],capture_output=True,text=True,timeout=10)
        state=[expected[0],f'stop=budget pc={pc:#x} opcode=0x00000000 retired={budget}',
               f'prx.calls={calls}',*(['prx.atexitspawn.descriptor=0x20080','prx.at_Exitspawn.descriptor=0x20078'] if budget>=2647 else []),f'ppu.main_tls_initialized={int(calls>0)}']
        if (step.returncode,step.stderr,step.stdout.splitlines())!=(1,'',state):
            raise SystemExit(f'Unexpected TLS call boundary at budget {budget}: {step.stderr}{step.stdout}')
        observed.append({'retired':budget,'next_pc':hex(pc),'import_calls':calls,'main_tls_initialized':bool(calls)})
    report['guest_call_boundaries']=observed
    report.update(cell_thread_guest_instructions_retired=10937, guest_main_reached=True, guest_puts_reached=True, expected_guest_output_observed=True, guest_exit_observed=False)
    print(json.dumps(report,indent=2))

if __name__=='__main__':
    main()
