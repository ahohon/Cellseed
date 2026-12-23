#!/usr/bin/env python3
"""Exercise the actual bounded third poster with owned guest code and refusals."""
import os,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_semaphore_poster_overflow_fixture import image,MODES
from resolve_test_program import resolve_program
exe=resolve_program(sys.argv[1])
totals=(2184,2009,2009,1756,2047,2157,2046,2102,2113)
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'guest.elf'
    for mode,total in zip(MODES,totals):
        blob=image(mode);p.write_bytes(blob)
        r=subprocess.run([exe,'--lv2-cell-page-thread-semaphore-poster-overflow',p,'10000'],cwd=d,capture_output=True,text=True,timeout=60)
        assert not r.stderr and r.returncode==int(mode!='normal'),(mode,r.stdout,r.stderr)
        assert 'stop='+('guest-exit' if mode=='normal' else 'model-limit') in r.stdout and f'retired={total}' in r.stdout,(mode,r.stdout)
        if mode=='normal':
            assert 'creates=3 joined=3 retired=244 live=0 id=0x1000014 exit_value=0x98 slot=9' in r.stdout
            assert 'lv2.virtual_us=10000000' in r.stdout
            assert 'lv2.exit_status=0' in r.stdout
        else:
            assert 'lv2.exit_status=' not in r.stdout
        assert os.listdir(d)==[p.name] and p.read_bytes()==blob
        print(mode,total,'PASS')
print('9 owned third-poster modes PASS')
