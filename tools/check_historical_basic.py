#!/usr/bin/env python3
"""Check exact stdout AND termination of the pinned, unmodified PS3 autotest."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import stat
import subprocess
import tempfile

ELF=(89100,'0151db76af99c9c90973f34c92ec38fb079307c0fb2c2a205b3ec3bf78396b4d')
EXPECTED=(13,'03ba204e50d126e4674c005e04d82e84c21366780af1f43bd54a37816b6ab340')
STOP=re.compile(r'stop=([a-z-]+) pc=(0x[0-9a-f]+) opcode=(0x[0-9a-f]{8}) retired=(\d+)')
CHANNEL=re.compile(r'lv2\.tty\.channel=(\d+) bytes=(\d+) text="(.*)"(?: omitted=(\d+))?')
ESC={10:r'\n',13:r'\r',9:r'\t',34:r'\"',92:r'\\'}

def escaped(b):
    return ''.join(ESC[c] if c in ESC else chr(c) if 32<=c<127 else f'\\x{c:02x}' for c in b)

def pinned(path,reference):
    n,digest=reference
    if not stat.S_ISREG(path.stat().st_mode):raise ValueError('input must be a regular file')
    with path.open('rb') as f:data=f.read(n+1)
    if len(data)!=n or hashlib.sha256(data).hexdigest()!=digest:raise ValueError('input does not match pinned length/SHA-256')
    return data

def evaluate(report,tool_status,expected):
    if len(report)>65536:raise ValueError('report exceeds fixed limit')
    stop=None;status=None;channels={};matched=False;tls=None;bad=False;syscall=None
    for line in report.splitlines():
        if line.startswith('stop='):
            res=STOP.fullmatch(line)
            if not res or stop is not None:raise ValueError('malformed or duplicate stop')
            stop=res.groups()
        elif line.startswith('lv2.tty.channel='):
            row=CHANNEL.fullmatch(line)
            if not row:raise ValueError('malformed TTY')
            key,num,fragment,omitted=row.groups();key=int(key);num=int(num)
            if not 0<=key<16 or not 1<=num<=16384 or key in channels:raise ValueError('invalid channel/count')
            cutoff=max(0,num-256)
            if (int(omitted) if omitted is not None else 0)!=cutoff:raise ValueError('incorrect TTY preview count')
            channels[key]=num
            if key==0:matched=(num==len(expected) and not cutoff and escaped(expected)==fragment)
        elif line.startswith('lv2.exit_status='):
            value=line.removeprefix('lv2.exit_status=')
            if not re.fullmatch(r'-?\d+',value) or status is not None:raise ValueError('invalid guest exit status')
            status=int(value)
        elif line.startswith('ppu.main_tls_initialized='):
            if tls is not None or not re.fullmatch(r'ppu\.main_tls_initialized=[01]',line):raise ValueError('invalid TLS evidence')
            tls=line.endswith('=1')
        elif line.startswith('lv2.unhandled_id='):
            raw=line.removeprefix('lv2.unhandled_id=')
            if syscall is not None or not re.fullmatch(r'\d+',raw):raise ValueError('invalid syscall diagnostic')
            syscall=int(raw);bad=True
        elif line.startswith(('prx.fault=','prx.unhandled=')):bad=True
    if stop is None or tls is None or sum(channels.values())>16384:raise ValueError('incomplete report')
    if (stop[0]=='unhandled-syscall')!=(syscall is not None):raise ValueError('inconsistent syscall diagnostic')
    if (stop[0]=='guest-exit')!=(status is not None):raise ValueError('inconsistent guest stop/exit status')
    clean=(stop[0]=='guest-exit' and status==0 and tool_status==0 and not bad)
    # This fixture expects no warnings on other channels. Distinguish such output
    # from stdout, and don't treat it as a pass even when stdout alone matches.
    unexpected=sum(value for key,value in channels.items() if key!=0)
    return dict(stop=stop[0],unhandled_syscall=syscall,pc=stop[1],opcode=stop[2],retired=int(stop[3]),main_tls=tls,
                guest_exit_status=status,stdout_channel=0,stdout_bytes=channels.get(0,0),
                other_tty_bytes=unexpected,stdout_exact=matched,clean_exit=clean,
                complete=bool(tls and matched and not unexpected and clean))

def run(exe,elf,expected,budget):
    if not 1<=budget<=10_000_000:raise ValueError('budget outside 1..10000000')
    app=exe.resolve(strict=True);data=pinned(elf,ELF);reference=pinned(expected,EXPECTED)
    with tempfile.TemporaryDirectory() as work:
        # Fixed, non-sensitive guest argv[0]; copy the verified bytes, not a path
        # reopened after hashing. Reference output is never written to guest files.
        path=Path(work)/'basic.ppu.elf';path.write_bytes(data)
        r=subprocess.run([str(app),'--lv2-cell-thread',str(path),str(budget)],capture_output=True,timeout=30)
        if r.returncode not in (0,1):raise ValueError('emulator did not finish normally')
        result=evaluate(r.stdout.decode('ascii'),r.returncode,reference)
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('emulator',type=Path);p.add_argument('elf',type=Path)
    p.add_argument('expected',type=Path);p.add_argument('--budget',type=int,default=100000)
    a=p.parse_args()
    try:result=run(a.emulator,a.elf,a.expected,a.budget)
    except (OSError,ValueError,subprocess.TimeoutExpired) as e:p.exit(2,f'cannot verify: {e}\n')
    print(json.dumps(result,sort_keys=True));return 0 if result['complete'] else 1

if __name__=='__main__':raise SystemExit(main())
