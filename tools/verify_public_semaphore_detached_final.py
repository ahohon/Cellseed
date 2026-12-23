#!/usr/bin/env python3
"""Validate actual unchanged public semaphore execution and precise next refusal."""
import argparse,hashlib,os,subprocess,tempfile
from pathlib import Path
ELF_SHA='d40bcfc1d19fb7140b367f48ba319b0fbf96c7b6469bc85bd42e41900aec04c7'
REF_SHA='54fa723a0cdd66aec67ae92a6baf749ba15554f1c31311155a48e55a8eb1d1c7'
p=argparse.ArgumentParser(description=__doc__)
for name in ('emulator','observer','elf','reference'):p.add_argument(name,type=Path)
a=p.parse_args();elf=a.elf.read_bytes();ref=a.reference.read_bytes()
assert len(elf)==91384 and hashlib.sha256(elf).hexdigest()==ELF_SHA
assert len(ref)==2072 and hashlib.sha256(ref).hexdigest()==REF_SHA
exe=a.emulator.resolve(strict=True);observer=a.observer.resolve(strict=True)
with tempfile.TemporaryDirectory() as d:
    fn=Path(d)/'sys_semaphore.ppu.elf';fn.write_bytes(elf)
    def run(cmd,rc):
        r=subprocess.run(cmd,cwd=d,capture_output=True,text=True,timeout=60)
        assert r.returncode==rc and not r.stderr,r.stderr
        assert os.listdir(d)==[fn.name] and fn.read_bytes()==elf and a.elf.read_bytes()==elf and a.reference.read_bytes()==ref
        return r.stdout.splitlines()
    old=run([exe,'--lv2-cell-page-thread-semaphore-poster-second',fn,'5000000'],1)
    assert 'stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=190800' in old and 'prx.fault=sysPrxForUser:0x24a1ea07' in old
    cli=run([exe,'--lv2-cell-page-thread-semaphore-detached-final',fn,'5000000'],1);obs=run([observer],0)
    stop='stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=190893'
    assert stop in cli and stop in obs and 'prx.fault=sysPrxForUser:0x24a1ea07' in cli
    assert 'lv2.semaphores creates=2 destroys=1 gets=5 acquired=5 try_busy=1 posts=2 enqueued=5 woken=3 timeouts=1 deadlocks=0 reaped=0 peak_waiters=3 pending=1 live=1' in cli
    assert 'lv2.thread_exit attempts=7 completed=7 caller=0x1000010 value=0x0 tls_tp=0xd017b030' in cli
    assert 'lv2.sequential_join creates=1 joined=1 retired=53 live=0 id=0x100000d value=0x0' in cli
    assert 'lv2.detached creates=4 reaped=3 retired=3277 live=1 last_id=0x1000013 last_reaped_id=0x1000010' in cli
    assert 'lv2.detached_pair active=1 second_live=0 second_retired=1079 last_slot=0 last_reaped_slot=7' in cli
    assert 'lv2.detached_trio active=1 third_live=0 third_retired=1079' in cli
    assert 'lv2.virtual_us=6000001' in cli
    assert 'lv2.joinable_wave creates=2 joined=2 retired=178 live=0 id=0x1000012 exit_value=0x0 slot=9 tail_retired=178' in cli
    assert 'lv2.sleep enqueued=4 completed=4 immediate=0 pending=0 last_caller=0x1 seconds=2 deadline_us=6000001' in cli
    assert 'final detached ID0x1000013 reuses genuinely reaped slot0, forty retired and real indefinite wait' in obs[1]
    assert 'next joinable descriptor 0x20078' in obs[1] and 'argument=30' in obs[1]
    assert not any(s.startswith('lv2.exit_status=') for s in cli+obs)
    assert any(s.startswith('lv2.tty.channel=0 bytes=2043 ') for s in cli)
    actual=bytes.fromhex(next(s.split('=',1)[1] for s in obs if s.startswith('tty_hex=')))
    assert len(actual)==2043 and actual==ref[:len(actual)] and actual!=bytes([ref[0]^1])+ref[1:len(actual)]
    assert actual[1918:]==b"sys_semaphore_wait: Thread woke up successfully\nsys_semaphore_wait: Thread woke up successfully\nsys_semaphore_get_value: 0x0\n"
    print(stop);print(obs[1]);print(f'exact {len(actual)}/{len(ref)} TTY prefix SHA256={hashlib.sha256(actual).hexdigest()}, old semaphore second-poster profile intact, guest process exit not achieved')
