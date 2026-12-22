#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_third_sibling_fixture import image,MODES
from make_lv2_sibling_thread_fixture import image as sibling_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-third-sibling-sync'
# total, main, worker, nested, sibling, third, creates, blocked, ids, exits, last, sleeps, completions, immediate, clock, stop
CASES={
    'third-first':(710,132,208,107,123,140,4,2,5,4,0,0,0,0,0,'guest-exit'),
    'first-first':(710,132,208,107,123,140,4,4,5,4,0,0,0,0,0,'guest-exit'),
    'third-fault':(619,97,156,107,123,136,4,2,5,2,4,0,0,0,0,'unsupported-instruction'),
    'bad-priority':(331,97,144,60,30,0,3,1,3,0,1,0,0,0,0,'model-limit'),
    'bad-descriptor':(331,97,144,60,30,0,3,1,3,0,1,0,0,0,0,'model-limit'),
    'detached':(331,97,144,60,30,0,3,1,3,0,1,0,0,0,0,'model-limit'),
    'fourth-sibling':(451,97,174,90,60,30,4,1,4,0,1,0,0,0,0,'model-limit'),
    'foreign-join':(510,237,153,70,40,10,4,0,4,0,0,0,0,0,0,'model-limit'),
    'parent-early-exit':(375,97,155,71,41,11,4,1,4,0,1,0,0,0,0,'model-limit'),
    'join-other-output':(383,97,157,73,43,13,4,1,4,0,1,0,0,0,0,'model-limit'),
    'third-foreign-join':(532,97,156,107,101,71,4,2,5,1,4,0,0,0,0,'model-limit'),
    'stack-fault':(527,97,156,107,99,68,4,2,5,1,4,0,0,0,0,'memory-fault'),
    'flag-wake':(752,132,244,107,123,146,4,2,5,4,0,0,0,0,0,'guest-exit'),
    'mutex-transfer':(985,132,426,107,123,197,4,2,5,4,0,0,0,0,0,'guest-exit'),
    'timer-sleep':(715,132,208,107,123,145,4,2,5,4,0,1,1,0,1000000,'guest-exit'),
    'timer-zero':(715,132,208,107,123,145,4,2,5,4,0,0,0,1,0,'guest-exit'),
    'timer-limit':(528,97,156,107,99,69,4,2,5,1,4,0,0,0,0,'model-limit'),
    'timer-order':(715,132,208,107,123,145,4,3,5,4,0,2,2,0,2000000,'guest-exit'),
    'timer-same':(715,132,208,107,123,145,4,2,5,4,0,2,2,0,1000000,'guest-exit'),
    'main-sleep':(715,137,208,107,123,140,4,1,5,4,0,1,1,0,1000000,'guest-exit'),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(total,main,worker,nested,sibling,third,creates,blocked,ids,exits,last,sleeps,completed,immediate,clock,stop) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={4 if success else 0} blocked_joins={blocked} exits={exits} identities={ids}',r.stdout)
                self.assertIn(f'lv2.nested retired={nested} nested_live={int(not success)}',r.stdout)
                self.assertIn(f'lv2.sibling retired={sibling} sibling_live={int(not success)}',r.stdout)
                self.assertIn(f'lv2.third_sibling retired={third} third_sibling_live={int(not success and creates==4)}',r.stdout)
                self.assertIn(f'last_context={last}',r.stdout)
                self.assertIn(f'lv2.sleep enqueued={sleeps} completed={completed} immediate={immediate} pending=0',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                else:self.assertNotIn('lv2.virtual_us=',r.stdout)
                if success:self.assertIn('lv2.exit_status=0',r.stdout)
                else:self.assertNotIn('lv2.exit_status',r.stdout)
    def test_old_profile_does_not_admit_third_sibling(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-sibling-sync');self.assertEqual(r.returncode,1)
        self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout);self.assertIn('retired=331',r.stdout)
        self.assertNotIn('lv2.third_sibling',r.stdout)
    def test_two_siblings_unchanged_under_new_profile(self):
        r=self.execute(sibling_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=506',r.stdout);self.assertIn('lv2.third_sibling retired=0 third_sibling_live=0',r.stdout)
    def test_budget_not_sleep_completion(self):
        r=self.execute(image('timer-sleep'),budget=530);self.assertEqual(r.returncode,1)
        self.assertIn('stop=budget',r.stdout);self.assertIn('retired=530',r.stdout)
        self.assertIn('lv2.sleep enqueued=1 completed=0 immediate=0 pending=1',r.stdout)
        self.assertNotIn('lv2.virtual_us=',r.stdout);self.assertNotIn('lv2.exit_status',r.stdout)
    def test_memory_and_slicing(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(tuple(CASES),MODES)
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 third sibling memory/scheduler checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
