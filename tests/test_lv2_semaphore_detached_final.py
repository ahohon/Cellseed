#!/usr/bin/env python3
"""Real owned semaphore guest cases and isolated direct run."""
import os,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_semaphore_detached_final_fixture import image,MODES
from resolve_test_program import resolve_program
exe,observer=(resolve_program(a) for a in sys.argv[1:])
totals=(2034,2046,2007,2007,2047,1623,1744,1753,1758,1753,1753,1754,1990,1990,1990,2010,2021,1989,1988,2043)
with tempfile.TemporaryDirectory() as d:
    files=[]
    for mode,total in zip(MODES,totals):
        fn=Path(d)/'guest.elf';blob=image(mode);fn.write_bytes(blob)
        r=subprocess.run([exe,'--lv2-cell-page-thread-semaphore-detached-final',fn,'10000'],cwd=d,capture_output=True,text=True,timeout=60)
        neg=mode not in ('normal','overflow','main-timeout')
        assert (r.returncode,r.stderr)==(int(neg),'') and ('stop=model-limit' if neg else 'stop=guest-exit') in r.stdout and f'retired={total}' in r.stdout
        assert 'lv2.detached creates=' in r.stdout
        assert os.listdir(d)==[fn.name] and fn.read_bytes()==blob
        fn.unlink();files.append((mode,blob))
    paths=[]
    for mode,blob in files:
        fn=Path(d)/(mode+'.elf');fn.write_bytes(blob);paths.append(fn)
    r=subprocess.run([observer,*paths],cwd=d,capture_output=True,text=True,timeout=60)
    assert r.returncode==0 and not r.stderr,r.stderr
    assert set(os.listdir(d))=={f.name for f in paths} and all(f.read_bytes()==blob for f,(_,blob) in zip(paths,files))
    print(r.stdout.strip());print('20 owned final detached semaphore CLI modes PASS')
