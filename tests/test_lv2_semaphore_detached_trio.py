#!/usr/bin/env python3
"""Real owned semaphore guest cases and isolated direct run."""
import os,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_semaphore_detached_trio_fixture import image,MODES
from resolve_test_program import resolve_program
exe,observer=(resolve_program(a) for a in sys.argv[1:])
totals=(1480,1443,1452,1604,1451,1369,1359,1457,1341,1099,912,1139,1099,1099,1109,1100,1130,1130,1339,1424,1393,1452)
with tempfile.TemporaryDirectory() as d:
    files=[]
    for mode,total in zip(MODES,totals):
        fn=Path(d)/'guest.elf';blob=image(mode);fn.write_bytes(blob)
        r=subprocess.run([exe,'--lv2-cell-page-thread-semaphore-detached-trio',fn,'10000'],cwd=d,capture_output=True,text=True,timeout=60)
        neg=mode not in ('fifo','batch','overflow','deadline','deadline-before','main-timeout')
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
    print(r.stdout.strip());print('22 owned detached trio semaphore CLI modes PASS')
