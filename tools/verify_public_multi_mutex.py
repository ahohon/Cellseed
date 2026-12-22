#!/usr/bin/env python3
"""Verify complete original public event-flag TTY and genuine lifecycle (not process exit)."""
import argparse,hashlib,os,subprocess,tempfile
from pathlib import Path
from verify_public_joinable_wave import ELF_SHA,REF_SHA
p=argparse.ArgumentParser(description=__doc__)
for name in ('emulator','observer','elf','reference'):p.add_argument(name,type=Path)
a=p.parse_args();elf=a.elf.read_bytes();ref=a.reference.read_bytes()
assert len(elf)==93304 and hashlib.sha256(elf).hexdigest()==ELF_SHA
assert len(ref)==2790 and hashlib.sha256(ref).hexdigest()==REF_SHA
exe=a.emulator.resolve(strict=True);observer=a.observer.resolve(strict=True)
with tempfile.TemporaryDirectory() as d:
    fn=Path(d)/'sys_event_flag.ppu.elf';fn.write_bytes(elf)
    def run(cmd,rc):
        r=subprocess.run(cmd,cwd=d,capture_output=True,text=True,timeout=60)
        assert r.returncode==rc and not r.stderr,r.stderr
        assert os.listdir(d)==[fn.name] and fn.read_bytes()==elf and a.elf.read_bytes()==elf and a.reference.read_bytes()==ref
        return r.stdout.splitlines()
    old=run([exe,'--lv2-cell-page-thread-joinable-wave',fn,'5000000'],1)
    assert 'stop=model-limit pc=0x1ff0008 opcode=0x44000002 retired=242804' in old and 'prx.fault=sysPrxForUser:0x1573dc3f' in old
    cli=run([exe,'--lv2-cell-page-thread-multi-mutex',fn,'5000000'],1);obs=run([observer],0)
    stop='stop=unhandled-syscall pc=0x11af8 opcode=0x44000002 retired=251991'
    assert stop in cli and stop in obs and 'lv2.unhandled_id=988' in cli
    assert 'lv2.multi_mutex peak_waiters=3 partial_transfers=2 last_owner=0x100000a last_woken=0x100000b last_remaining=0' in cli
    assert 'lv2.detached creates=4 reaped=4 retired=4342 live=0 last_id=0x100000b last_reaped_id=0x100000b' in cli
    assert 'lv2.zombies master_exits=1 pending=5 orphan_joins=0 process_reaps=0' in cli
    assert not any(s.startswith('lv2.exit_status=') for s in cli+obs)
    assert any(s.startswith('lv2.tty.channel=0 bytes=2790 ') for s in cli)
    actual=bytes.fromhex(next(s.split('=',1)[1] for s in obs if s.startswith('tty_hex=')))
    assert actual==ref and actual!=bytes([ref[0]^1])+ref[1:]
    print(stop);print(obs[1]);print(f'exact {len(actual)}/{len(ref)} TTY SHA256={hashlib.sha256(actual).hexdigest()}, +255 actual bytes, old profile intact, guest process exit not achieved')
