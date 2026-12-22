#!/usr/bin/env python3
"""Independent real multiwait guest execution, isolated files and direct observer."""
import os,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_multi_mutex_fixture import image,MODES
from resolve_test_program import resolve_program
exe,observer=(resolve_program(a) for a in sys.argv[1:])
totals=(1669,1669,1724,1581,1649,2593,2479,2315,2327)
with tempfile.TemporaryDirectory() as d:
    files=[]
    for mode,total in zip(MODES,totals):
        fn=Path(d)/'guest.elf';blob=image(mode);fn.write_bytes(blob)
        r=subprocess.run([exe,'--lv2-cell-page-thread-multi-mutex',fn,'10000'],cwd=d,capture_output=True,text=True,timeout=60)
        neg=mode in ('priority-main','alias-deadline')
        assert (r.returncode,r.stderr)==(int(neg),'') and ('stop=model-limit' if neg else 'stop=guest-exit') in r.stdout and f'retired={total}' in r.stdout
        assert 'peak_waiters='+str(4 if mode.startswith('atomic-') or mode=='priority-main' else 3) in r.stdout
        assert os.listdir(d)==[fn.name] and fn.read_bytes()==blob
        fn.unlink()
        files.append((mode,blob))
    paths=[]
    for mode,blob in files:
        fn=Path(d)/(mode+'.elf');fn.write_bytes(blob);paths.append(fn)
    r=subprocess.run([observer,*paths],cwd=d,capture_output=True,text=True,timeout=60)
    assert r.returncode==0 and not r.stderr,r.stderr
    assert set(os.listdir(d))=={f.name for f in paths} and all(f.read_bytes()==blob for f,(_,blob) in zip(paths,files))
    print(r.stdout.strip());print('9 owned CLI modes PASS')
