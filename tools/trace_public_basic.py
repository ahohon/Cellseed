#!/usr/bin/env python3
"""Replay the SHA-pinned, unchanged public PS3 ELF from its real entry at fixed budgets.
No downloads. --expect verifies a known historical stage; --observe reports without asserting success.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile
from repro_public_basic import SHA, SIZE

# Each checkpoint (budget, next-PC, calls, TLS ready) is from an independent CLI run.
CHECKS=(
 (4,0x1023c,0,0),(23,0x1038c,0,0),(30,0x187e8,0,0),(38,0x1ff0068,0,0),
 (39,0x1ff006c,1,1),(40,0x103a8,1,1),(47,0x103c4,1,1),(48,0x103c8,1,1),
 (59,0x103d0,1,1),(79,0x17578,1,1),(104,0x18788,1,1),(112,0x1ff0038,1,1),
 (113,0x1ff003c,2,1),(114,0x172b4,2,1),(119,0x172c8,2,1),(123,0x172d8,2,1),
 (124,0x172dc,2,1),(125,0x172e0,2,1),(126,0x172e4,2,1),(127,0x172e8,2,1),
 (151,0x10434,2,1),(166,0x1ff0038,2,1),(171,0x12a08,3,1),(182,0x11480,3,1),
 (190,0x114a0,3,1),(217,0x12918,4,1),(221,0x114a8,4,1),(222,0x114ac,4,1),
 (223,0x114b0,4,1),(239,0x18788,4,1),(255,0x12924,5,1),(290,0x12924,6,1),
 (300,0x114cc,6,1),(301,0x114d0,6,1),
 (302,0x114d4,6,1),(303,0x114d8,6,1),(304,0x114dc,6,1),(305,0x114e0,6,1),
 (345,0x1ff0038,6,1),(346,0x1ff003c,7,1),(485,0x1ff0038,10,1),(486,0x1ff003c,11,1),
 (1200,0x12650,11,1),(2564,0x1ff0078,11,1),(2565,0x1ff007c,12,1),(2600,0x106cc,12,1),
 (2624,0x104b0,12,1),(2625,0x18768,12,1),(2633,0x1ff0028,12,1),
 (2634,0x1ff002c,13,1),(2635,0x104b4,13,1),(2637,0x104bc,13,1),(2638,0x18828,13,1),
 (2646,0x1ff0088,13,1),(2647,0x1ff008c,14,1),(2648,0x104c0,14,1),(2651,0x104cc,14,1),
 (2652,0x104d0,14,1),(2653,0x10630,14,1),(2654,0x10634,14,1),(2659,0x10648,14,1),
 (2660,0x10ef8,14,1),(2670,0x1143c,14,1),(2684,0x127fc,14,1),(2685,0x187a8,14,1),
 (2693,0x1ff0048,14,1),(2694,0x1ff004c,15,1),(2695,0x12800,15,1),
 (2857,0x14d88,17,1),(2858,0x14d8c,17,1),(2958,0x158d4,18,1),(2959,0x158d8,18,1),
 (2960,0x158dc,18,1),(2961,0x158e0,18,1),(3032,0x14e68,19,1),(3033,0x14e6c,19,1),
 (3034,0x14e70,19,1),(3035,0x14e74,19,1),(3100,0x180bc,19,1),(3101,0x180c0,19,1),
 (3102,0x180c4,19,1),(3103,0x180c8,19,1),(3108,0x180dc,19,1),(3109,0x180e0,19,1),
 (3110,0x180e4,19,1),(3123,0x18118,19,1),(3124,0x1811c,19,1),(3125,0x18120,19,1),
 (3384,0x1255c,20,1),(3385,0x12560,20,1),(4061,0x1255c,23,1),(4062,0x12560,23,1),
 (4726,0x1255c,26,1),(4727,0x12560,26,1),(5379,0x1255c,29,1),(5380,0x12560,29,1),
 (6020,0x1255c,32,1),(6021,0x12560,32,1),(6649,0x1255c,35,1),(6650,0x12560,35,1),
 (7266,0x1255c,38,1),(7267,0x12560,38,1),(7871,0x1255c,41,1),(7872,0x12560,41,1),
 (8461,0x1255c,44,1),(8462,0x12560,44,1),(9049,0x1255c,47,1),(9050,0x12560,47,1),
 (9625,0x1255c,50,1),(9626,0x12560,50,1),(10000,0x18014,52,1),(10306,0x1255c,54,1),
 (10307,0x12560,54,1),(10750,0x1255c,57,1),(10751,0x12560,57,1),(10936,0x10af0,58,1)
)
# last budget with a budget stop; supported imports; actual terminal fields
STAGES={
 '0.18': (10936,9,'unhandled-syscall',0x10af0,0x44000002,10937,58,{'lv2.unhandled_id':'988'}),
 '0.19': (10936,10,'unhandled-syscall',0x10af0,0x44000002,10937,58,{'lv2.unhandled_id':'988'}),
 'rldimi': (3123,9,'unsupported-instruction',0x18118,0x7d2b50f8,3123,19,{}),
 'nor': (3124,9,'unsupported-instruction',0x1811c,0x7d600074,3124,19,{}),
 '0.17': (3109,9,'unsupported-instruction',0x180e0,0x7908442c,3109,19,{}),
 'destroy': (3101,9,'unsupported-instruction',0x180c0,0x7c001a2c,3101,19,{}),
 'mtocrf': (3101,8,'unsupported-instruction',0x180c0,0x7c001a2c,3101,19,{}),
 'neg': (3033,8,'unsupported-instruction',0x14e6c,0x7d908120,3033,19,{}),
 '0.16': (2959,8,'unsupported-instruction',0x158d8,0x7d2900d0,2959,18,{}),
 'thread-id': (2857,8,'unsupported-instruction',0x14d88,0x7d800026,2857,17,{}),
 '0.15': (301,5,'unsupported-instruction',0x114d0,0x7c000734,301,6,{}),
 'args': (112,2,'unhandled-import',0x1ff0038,0x44000002,113,2,
          {'prx.unhandled':'sysPrxForUser:0x2f85c0ef'}),
 'mutex': (123,3,'unhandled-syscall',0x172d8,0x44000002,124,2,{'lv2.unhandled_id':'352'}),
 'memory-info': (126,3,'unsupported-instruction',0x172e4,0x5400653e,126,2,{}),
 'rlwinm': (222,3,'unsupported-instruction',0x114ac,0x7f9ef800,222,4,{}),
 'signed-cmp': (301,3,'unsupported-instruction',0x114d0,0x7c000734,301,6,{}),
 'extsh': (2633,3,'unhandled-import',0x1ff0028,0x44000002,2634,13,
           {'prx.unhandled':'sysPrxForUser:0x2c847572'}),
 'exit-hooks': (2651,7,'unsupported-instruction',0x104cc,0x7f8307b4,2651,14,{}),
 'extsw': (2693,7,'unhandled-import',0x1ff0048,0x44000002,2694,15,
           {'prx.unhandled':'sysPrxForUser:0x350d454e'})
}

def hook_fields(stage,retired):
    # These descriptors become observable only on the two real registration traps.
    result={}
    if stage in ('exit-hooks','extsw','thread-id','0.16','neg','mtocrf','destroy','0.17','rldimi','nor','0.18','0.19'):
        if retired>=2634:result['prx.atexitspawn.descriptor']='0x20080'
        if retired>=2647:result['prx.at_Exitspawn.descriptor']='0x20078'
    if stage in ('0.18','0.19'):
        # Each of the 13 transitions was independently located by repeated normal CLI runs.
        writes=(3385,4062,4727,5380,6021,6650,7267,7872,8462,9050,9626,10307,10751)
        count=sum(n<=retired for n in writes)
        if count:
            preview=('Hello World!'+chr(10))[:count].replace(chr(10),r'\n')
            result['lv2.tty.channel']=f'0 bytes={count} text="{preview}"'
    return result

def stdout_fields(text):
    lines=text.splitlines()
    def one(pattern):
        prefix=pattern.split('=',1)[0]+'='
        if sum(row.startswith(prefix) for row in lines)!=1:raise ValueError(f'missing/duplicate {prefix}')
        found=[m.groups() for row in lines if (m:=re.fullmatch(pattern,row))]
        if len(found)!=1:raise ValueError(f'expected exactly one row for {pattern}: {lines}')
        return found[0]
    total,known=one(r'prx.imports=(\d+) supported=(\d+)')
    why,pc,opcode,n=one(r'stop=([a-z-]+) pc=(0x[0-9a-f]+) opcode=(0x[0-9a-f]{8}) retired=(\d+)')
    calls,=one(r'prx.calls=(\d+)');tls,=one(r'ppu.main_tls_initialized=([01])')
    extra={}
    for row in lines:
        if row.startswith(('prx.imports=','stop=','prx.calls=','ppu.main_tls_initialized=')):continue
        key,sep,val=row.partition('=')
        if not sep or key in extra:raise ValueError(f'unexpected or duplicate CLI row: {row}')
        extra[key]=val
    return (int(total),int(known),why,int(pc,16),int(opcode,16),int(n),int(calls),int(tls),extra)

def check_file(f):
    with f.open('rb') as fd:data=fd.read(SIZE+1)
    if len(data)!=SIZE or not data.startswith(b'\x7fELF') or hashlib.sha256(data).hexdigest()!=SHA:
        raise ValueError('not the documented, SHA-pinned, public plaintext basic.ppu.elf')
    return data

def trace(exe,source,stage=None):
    data=check_file(source);exe=exe.resolve(strict=True)
    spec=STAGES[stage] if stage else None
    checkpoints=[c for c in CHECKS if spec is None or c[0]<=spec[0]]
    budgets=[c[0] for c in checkpoints]+[12000 if stage is None or stage in ('0.18','0.19') else 10000]
    report={'mode':'--lv2-cell-thread','sha256':SHA,'revision':'b5cff063354cbfaa8027621f39561e4a2a1543dc',
            'expected_stage':stage,'matching':None if spec is None else True,'runs':[]}
    with tempfile.TemporaryDirectory() as tmp:
        # Same bytes, same canonical guest argv[0], for every stage. No outside code enters the release.
        guest=Path(tmp)/'basic.ppu.elf';guest.write_bytes(data)
        for i,b in enumerate(budgets):
            proc=subprocess.run([exe,'--lv2-cell-thread',guest,str(b)],capture_output=True,timeout=10)
            out=proc.stdout.decode('utf-8','backslashreplace');err=proc.stderr.decode('utf-8','backslashreplace')
            row={'budget':b,'exit':proc.returncode,'stdout':out.splitlines(),'stderr':err}
            report['runs'].append(row)
            try:
                fields=stdout_fields(out)
                _,_,why,pc,opc,n,calls,tls,extra=fields
                row.update(stop=why,pc=hex(pc),opcode=f'0x{opc:08x}',retired=n,calls=calls,tls_ready=bool(tls))
                if spec:
                    if i==len(checkpoints):
                        _,known,reason,at,op,ret,num,details=spec
                        expected=(12,known,reason,at,op,ret,num,1,{**hook_fields(stage,ret),**details})
                    else:
                        ret,at,num,ready=checkpoints[i]
                        expected=(12,spec[1],'budget',at,0,ret,num,ready,hook_fields(stage,ret))
                    if fields!=expected or proc.returncode!=1 or err:
                        row['mismatch']='stage expectation differs';report['matching']=False
            except ValueError as exc:
                row['unparsed']=str(exc)
                if spec:report['matching']=False
        if guest.read_bytes()!=data:raise ValueError('emulator modified the temporary ELF')
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--emulator',required=True,type=Path)
    g=p.add_mutually_exclusive_group(required=True);g.add_argument('--expect',choices=tuple(STAGES))
    g.add_argument('--observe',action='store_true');p.add_argument('elf',type=Path);a=p.parse_args()
    try:report=trace(a.emulator,a.elf,a.expect)
    except (OSError,ValueError,subprocess.TimeoutExpired) as e:p.exit(2,f'public trace: {e}\n')
    print(json.dumps(report,indent=2))
    return 3 if report['matching'] is False else 0
if __name__=='__main__':raise SystemExit(main())
