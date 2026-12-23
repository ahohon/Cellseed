#!/usr/bin/env python3
"""Validate actual unchanged public semaphore execution, full bytes, and exact unresolved stop."""
import hashlib,os,subprocess,tempfile,sys
from pathlib import Path
exe,observer,elf,ref=(Path(a).resolve(strict=True) for a in sys.argv[1:])
blob=elf.read_bytes();expected=ref.read_bytes()
assert len(blob)==91384 and hashlib.sha256(blob).hexdigest()=='d40bcfc1d19fb7140b367f48ba319b0fbf96c7b6469bc85bd42e41900aec04c7'
assert len(expected)==2072 and hashlib.sha256(expected).hexdigest()=='54fa723a0cdd66aec67ae92a6baf749ba15554f1c31311155a48e55a8eb1d1c7'
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'sys_semaphore.ppu.elf';p.write_bytes(blob)
    def run(cmd,rc):
        r=subprocess.run(cmd,cwd=d,capture_output=True,text=True,timeout=60)
        assert r.returncode==rc and not r.stderr,(r.stdout,r.stderr)
        assert os.listdir(d)==[p.name] and p.read_bytes()==blob and elf.read_bytes()==blob and ref.read_bytes()==expected
        return r.stdout.splitlines()
    old=run([exe,'--lv2-cell-page-thread-semaphore-detached-final',p,'5000000'],1)
    assert 'stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=190893' in old
    cli=run([exe,'--lv2-cell-page-thread-semaphore-poster-overflow',p,'5000000'],1);obs=run([observer],0)
    stop='stop=unhandled-syscall pc=0x115c8 opcode=0x44000002 retired=195399'
    assert stop in cli and stop in obs and 'lv2.unhandled_id=988' in cli
    assert 'lv2.joinable_wave creates=3 joined=3 retired=267 live=0 id=0x1000014 exit_value=0x0 slot=9 tail_retired=267' in cli
    assert 'lv2.semaphores creates=2 destroys=1 gets=6 acquired=5 try_busy=1 posts=2 enqueued=5 woken=3 timeouts=1 deadlocks=0 reaped=0 peak_waiters=3 pending=1 live=1' in cli
    assert 'lv2.sleep enqueued=6 completed=6 immediate=0 pending=0 last_caller=0x1 seconds=2 deadline_us=9000001' in cli
    assert 'lv2.virtual_us=9000001' in cli
    assert not any(s.startswith('lv2.exit_status=') for s in cli+obs)
    assert any(s.startswith('lv2.tty.channel=0 bytes=2072 ') for s in cli)
    actual=bytes.fromhex(next(s.split('=',1)[1] for s in obs if s.startswith('tty_hex=')))
    assert actual==expected and actual[-29:]==b'sys_semaphore_get_value: 0x0\n'
    print(stop);print(obs[1]);print(f'exact {len(actual)}/{len(expected)} TTY bytes SHA256={hashlib.sha256(actual).hexdigest()}, prior profile intact, guest process exit not achieved')
