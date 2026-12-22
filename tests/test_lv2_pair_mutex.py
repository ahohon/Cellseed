#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_pair_mutex_fixture import image,MODES
from make_lv2_pair_flags_fixture import image as flags_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-pair-sync'
# total, main, worker, enqueued, transfers, timeouts, deadlocks, owner errors, live, virtual time, stop
CASES={
    'handoff':(473,350,123,1,1,0,0,1,0,0,'guest-exit'),
    'recursive':(531,408,123,1,1,0,0,1,0,0,'guest-exit'),
    'nonrecursive':(505,382,123,1,1,0,0,2,0,0,'guest-exit'),
    'timeout':(409,311,98,1,0,1,0,1,0,5,'guest-exit'),
    'deadlock':(392,285,107,2,0,0,1,0,2,0,'model-limit'),
    'reverse':(420,267,153,1,1,0,0,0,0,0,'guest-exit'),
    'worker-held-exit':(400,300,100,1,1,0,0,1,1,0,'model-limit'),
    'main-held-exit':(194,156,38,0,0,0,0,0,1,0,'model-limit'),
    'reap':(442,319,123,1,1,0,0,1,0,0,'guest-exit'),
    'forged':(102,102,0,0,0,0,0,0,1,0,'model-limit'),
    'mixed':(458,335,123,1,1,0,0,1,0,3,'guest-exit'),
    'mixed-equal':(427,335,92,1,0,1,0,1,0,5,'guest-exit'),
    'priority':(495,362,133,1,1,0,0,1,0,0,'guest-exit'),
    'priority-bad':(214,174,40,0,0,0,0,0,1,0,'memory-fault'),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(total,main,worker,enqueued,transfers,timeouts,deadlocks,errors,live,clock,stop) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                self.assertIn(f'lv2.thread_pair main={main} worker={worker}',r.stdout)
                self.assertIn(f'enqueued={enqueued} transfers={transfers} timeouts={timeouts} deadlocks={deadlocks} owner_errors={errors}',r.stdout)
                self.assertIn(f'reaped={int(name=="reap")} live={live}',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                else:self.assertNotIn('lv2.virtual_us=',r.stdout)
                if success:self.assertIn('lv2.exit_status=0',r.stdout)
                else:self.assertNotIn('lv2.exit_status',r.stdout)
    def test_old_profiles_do_not_admit_mutex(self):
        for profile in ('--lv2-cell-page-thread-pair','--lv2-cell-page-thread-pair-event-flags'):
            r=self.execute(image(),profile=profile);self.assertEqual(r.returncode,1)
            self.assertIn('prx.unhandled=sysPrxForUser:0x2f85c0ef',r.stdout)
            self.assertNotIn('lv2.pair_mutex',r.stdout)
    def test_old_event_path_still_works_in_sync_profile(self):
        r=self.execute(flags_image('dual-timeout'))
        self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=245',r.stdout)
        self.assertIn('waiters=0 enqueued=2 set_woken=0 cancel_woken=0 timeouts=2',r.stdout)
        self.assertIn('lv2.virtual_us=7',r.stdout)
    def test_memory_and_slicing(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(tuple(CASES),MODES)
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 pair mutex memory/scheduler checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
