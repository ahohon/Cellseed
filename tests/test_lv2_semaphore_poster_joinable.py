#!/usr/bin/env python3
"""Real owned semaphore guest cases and isolated direct run."""
import os,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_semaphore_poster_joinable_fixture import image,MODES
from resolve_test_program import resolve_program
exe,observer=(resolve_program(a) for a in sys.argv[1:])
totals=(1699,1708,1643,1436,1364,1364,1177,1104,1404,1357,1369,1365,1391,1391,1398,1464,1486,1404,1402,1460)
with tempfile.TemporaryDirectory() as d:
    files=[]
    for mode,total in zip(MODES,totals):
        fn=Path(d)/'guest.elf';blob=image(mode);fn.write_bytes(blob)
        r=subprocess.run([exe,'--lv2-cell-page-thread-semaphore-poster-joinable',fn,'10000'],cwd=d,capture_output=True,text=True,timeout=60)
        neg=mode not in ('normal','overflow-poster')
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
    print(r.stdout.strip());print('20 owned first joinable poster semaphore CLI modes PASS')
