#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_pair_flags_fixture import image,MODES
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-pair-event-flags'
# total, main, worker, enqueued, set wake, cancel wake, timeouts, deadlock, time, stop
CASES={
    'wake':(246,192,54,1,1,0,0,0,0,'guest-exit'),
    'cancel':(271,214,57,1,0,1,0,0,0,'guest-exit'),
    'timeout':(235,178,57,1,0,0,1,0,7,'guest-exit'),
    'deadlock':(194,149,45,1,0,0,0,1,0,'model-limit'),
    'single':(262,208,54,1,1,0,0,0,0,'guest-exit'),
    'dual':(255,198,57,2,0,1,1,0,3,'guest-exit'),
    'reverse':(201,134,67,1,1,0,0,0,0,'guest-exit'),
    'reverse-fault':(159,101,58,1,0,0,0,0,0,'unsupported-instruction'),
    'bad-output':(226,172,54,0,0,0,0,0,0,'guest-exit'),
    'dual-timeout':(245,188,57,2,0,0,2,0,7,'guest-exit'),
    'dual-alias':(197,152,45,1,0,0,0,0,0,'model-limit'),
    'cancel-alias':(194,149,45,1,0,0,0,0,0,'model-limit'),
    'and-clear-all':(232,178,54,1,1,0,0,0,0,'guest-exit'),
    'immediate':(288,234,54,1,1,0,0,0,0,'guest-exit'),
    'exit-reap':(241,187,54,1,1,0,0,0,0,'guest-exit'),
}
class Test(unittest.TestCase):
    def execute(self,mode,budget=2000,profile=PROFILE):
        raw=image(mode)
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(total,main,worker,enqueued,set_w,cancel_w,timeouts,deadlock,clock,stop) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(name);success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates=1 joins={int(success)}',r.stdout)
                self.assertIn(f'waiters={int(not success)} enqueued={enqueued} set_woken={set_w} cancel_woken={cancel_w} timeouts={timeouts} deadlocks={deadlock} live={int(not success)}',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                else:self.assertNotIn('lv2.virtual_us=',r.stdout)
                if success:self.assertIn('lv2.exit_status=0',r.stdout)
                else:self.assertNotIn('lv2.exit_status',r.stdout)
    def test_no_default_enable(self):
        for profile in ('--lv2-cell-page-thread-pair','--lv2-cell-page'):
            r=self.execute('wake',profile=profile);self.assertEqual(r.returncode,1)
            self.assertIn('lv2.unhandled_id=82',r.stdout);self.assertNotIn('lv2.pair_flags',r.stdout)
    def test_budget_not_time(self):
        r=self.execute('dual-timeout',budget=197);self.assertEqual(r.returncode,1)
        self.assertIn('stop=budget',r.stdout);self.assertIn('retired=197',r.stdout)
        self.assertIn('waiters=2 enqueued=2 set_woken=0 cancel_woken=0 timeouts=0',r.stdout)
        self.assertNotIn('lv2.virtual_us',r.stdout)
    def test_memory_and_slicing(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(tuple(CASES),MODES)
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 pair flags memory/scheduler checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip())
            self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
