#!/usr/bin/env python3
"""SHA-pinned public PS3 ELF dual observation. Never prints guest arguments as guest output."""
import argparse
import collections
import json
from pathlib import Path
import subprocess
import tempfile
from trace_public_basic import check_file,stdout_fields
from repro_public_basic import SHA


def escaped(seq):
    specials={9:r'\t',10:r'\n',13:r'\r',34:r'\"',92:r'\\'}
    return ''.join(specials.get(c,chr(c) if 32<=c<127 else f'\\x{c:02x}') for c in seq)


def parse(raw):
    e=[];tty=[];end=None
    for line in raw.splitlines():
        p=line.split();tag=p[0]
        if tag=='main':e.append(dict(event=tag,after=int(p[1]),pc=hex(int(p[2]))))
        elif tag=='puts':e.append(dict(event=tag,after=int(p[1]),pc=hex(int(p[2])),r3=hex(int(p[3])),
                                       nul_terminated=bool(int(p[4])),argument_hex='' if p[5]=='-' else p[5]))
        elif tag=='callback':e.append(dict(event=tag,after=int(p[1]),slot=int(p[2]),pc=hex(int(p[3]))))
        elif tag=='import':
            o=dict(event=tag,after=int(p[1]),trap_pc=hex(int(p[2])),library=p[3],nid=f'0x{int(p[4]):08x}',
                   arg0=hex(int(p[5])),post_r3=hex(int(p[6])),post_reason=p[7]);e.append(o)
            if len(p)==9:o['thread_id_in_guest_memory']=hex(int(p[8]))
        elif tag=='terminal' and end is None:
            end=dict(retired=int(p[1]),stop=p[2],pc=hex(int(p[3])),opcode=f'0x{int(p[4]):08x}',
                     imports=int(p[5]),tls_ready=bool(int(p[6])),hook_descriptors=[hex(int(p[7])),hex(int(p[8]))],
                     exit_status=None if p[9]=='none' else int(p[9]))
        elif tag=='tty' and end is not None:tty.append((int(p[1]),int(p[2])))
        else:raise ValueError(f'unknown or duplicate observation {line!r}')
    if end is None:raise ValueError('missing terminal')
    return e,end,tty


def audit(cli,probe,source,budget):
    data=check_file(source);cli=cli.resolve(strict=True);probe=probe.resolve(strict=True)
    with tempfile.TemporaryDirectory() as td:
        f=Path(td)/'basic.ppu.elf';f.write_bytes(data)
        live=subprocess.run([cli,'--lv2-cell-thread',f,str(budget)],capture_output=True,timeout=60)
        obs=subprocess.run([probe,f,str(budget)],capture_output=True,check=True,timeout=60)
        if f.read_bytes()!=data:raise ValueError('guest file changed')
    if live.stderr or obs.stderr:raise ValueError('nonempty stderr; refusing to certify run')
    events,end,tty=parse(obs.stdout.decode('ascii'))
    all_cli=live.stdout.decode('ascii').splitlines()
    tty_cli=[s for s in all_cli if s.startswith('lv2.tty.channel=')]
    _,_,why,pc,op,n,calls,tls,extra=stdout_fields('\n'.join(s for s in all_cli if not s.startswith('lv2.tty.channel=')))
    observed=(end['stop'],end['pc'],end['opcode'],end['retired'],end['imports'],end['tls_ready'])
    cli_stop=(why,hex(pc),f'0x{op:08x}',n,calls,bool(tls))
    if observed!=cli_stop:raise ValueError(f'step and normal CLI differ: {observed!r}/{cli_stop!r}')
    # Compare complete per-channel lengths and the real CLI's bounded, escaped preview.
    # The observer also keeps every byte in global event order, even after 256/ch.
    channels=collections.defaultdict(bytearray)
    for ch,b in tty:
        if not (0<=ch<16 and 0<=b<256):raise ValueError('bad TTY record')
        channels[ch].append(b)
    want=[f'lv2.tty.channel={ch} bytes={len(v)} text="{escaped(v[:256])}"'+
          (f' omitted={len(v)-256}' if len(v)>256 else '') for ch,v in sorted(channels.items())]
    if want!=tty_cli:raise ValueError('normal CLI and stepped guest TTY differ')
    exits=extra.get('lv2.exit_status')
    if (None if exits is None else int(exits))!=end['exit_status']:raise ValueError('guest exit disagrees')
    if live.returncode != (0 if why=='guest-exit' and end['exit_status']==0 else 1):raise ValueError('unexpected CLI process exit')
    hooks=[extra.get('prx.atexitspawn.descriptor','0x0'),extra.get('prx.at_Exitspawn.descriptor','0x0')]
    if hooks!=end['hook_descriptors']:raise ValueError('registered guest hooks disagree')
    if end['imports']!=sum(e['event']=='import' for e in events):raise ValueError('missing import observation')
    return dict(sha256=SHA,budget=budget,agreement=True,terminal=end,host_exit=live.returncode,events=events,
                tty_bytes_by_channel={str(ch):v.hex() for ch,v in sorted(channels.items())},tty_ordered_pairs=tty,
                normal_cli=all_cli)


STAGES={
    'thread-id':(2857,'0x14d88','0x7d800026',17),
    'mfcr':(2959,'0x158d8','0x7d2900d0',18),
    'neg':(3033,'0x14e6c','0x7d908120',19),
    'mtocrf':(3101,'0x180c0','0x7c001a2c',19),
    'dcbt':(3109,'0x180e0','0x7908442c',19),
    'rldimi':(3123,'0x18118','0x7d2b50f8',19),
    'nor':(3124,'0x1811c','0x7d600074',19),
    'cntlzd-stdout':(10937,'0x10af0','0x44000002',58),
}

def certify(report,stage=None,tty=None,exit_status=None):
    if stage:
        end=report['terminal'];events=report['events']
        if (end['retired'],end['pc'],end['opcode'],end['imports'])!=STAGES[stage]:
            raise ValueError('historical terminal profile differs')
        if stage=='cntlzd-stdout':
            if end['stop']!='unhandled-syscall' or 'lv2.unhandled_id=988' not in report['normal_cli'] or end['exit_status'] is not None:
                raise ValueError('expected actual syscall 988 after output without guest exit')
            certify(report,tty=STDOUT_REQUIREMENT)
        elif end['stop']!='unsupported-instruction' or end['exit_status'] is not None or report['tty_ordered_pairs']:
            raise ValueError('expected historical stop with NO guest exit or output')
        # The expected constant is compared only AFTER execution, never placed into guest state.
        if not any(x['event']=='main' and x['pc']=='0x10630' and x['after']==2654 for x in events):
            raise ValueError('main instruction did not retire')
        if not any(x['event']=='puts' and x['after']==2661 and x['pc']=='0x10ef8' and
                   x['r3']=='0x18928' and x['nul_terminated'] and x['argument_hex']=='48656c6c6f20576f726c6421'
                   for x in events):raise ValueError('puts argument mismatch')
        expected=[(2694,'0x350d454e'),(2712,'0x1573dc3f'),(2776,'0x350d454e')]
        if stage!='thread-id':expected.append((2897,'0x1573dc3f'))
        if stage not in ('thread-id','mfcr'):expected.append((3008,'0x1bc200f4'))
        for index,nid in expected:
            if not any(x['event']=='import' and x['after']==index and x['nid']==nid and x['post_r3']=='0x0' and
                       x['post_reason']=='budget' and (nid!='0x350d454e' or x.get('thread_id_in_guest_memory')=='0x1')
                       for x in events):raise ValueError(f'import transition differs at {index}')
    if tty is not None:
        ch,sep,payload=tty.partition(':')
        if not sep or not ch.isdecimal() or not 0<=int(ch)<16:raise ValueError('use --require-tty-hex CH:HEX')
        expected=bytes.fromhex(payload).hex()
        if not expected or report['tty_bytes_by_channel'].get(str(int(ch)))!=expected:
            raise ValueError('required exact TTY bytes not observed (a puts argument is not TTY)')
    if exit_status is not None and (report['terminal']['stop']!='guest-exit' or
                                    report['terminal']['exit_status']!=exit_status):
        raise ValueError('required guest exit was not observed')

STDOUT_REQUIREMENT='0:48656c6c6f20576f726c64210a'  # historical guest .write(fd=1) => TTY 0, not TTY 1

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--emulator',type=Path,required=True)
    p.add_argument('--probe',type=Path,required=True);p.add_argument('--budget',type=int,default=12000)
    p.add_argument('--expect-stage',choices=tuple(STAGES));g=p.add_mutually_exclusive_group()
    g.add_argument('--require-tty-hex');g.add_argument('--require-stdout',action='store_true')
    p.add_argument('--require-exit',type=int);p.add_argument('elf',type=Path);a=p.parse_args()
    if not 1<=a.budget<=1000000:p.error('budget 1..1000000')
    try:
        out=audit(a.emulator,a.probe,a.elf,a.budget)
        certify(out,a.expect_stage,STDOUT_REQUIREMENT if a.require_stdout else a.require_tty_hex,a.require_exit)
    except (OSError,ValueError,subprocess.SubprocessError) as e:p.exit(2,f'public observer: {e}\n')
    print(json.dumps(out,indent=2))
if __name__=='__main__':main()
