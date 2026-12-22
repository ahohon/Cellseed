#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_sibling_thread_fixture import image,MODES
from make_lv2_nested_thread_fixture import image as nested_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-sibling-sync'
# total, main, worker, nested, sibling, creates, blocked, ids, exits, last, stop
CASES={
    'second-first':(506,123,153,107,123,3,2,4,3,0,'guest-exit'),
    'first-first':(506,123,153,107,123,3,3,4,3,0,'guest-exit'),
    'sibling-fault':(441,97,118,107,119,3,2,4,1,3,'unsupported-instruction'),
    'bad-priority':(233,97,106,30,0,2,1,2,0,1,'model-limit'),
    'bad-descriptor':(233,97,106,30,0,2,1,2,0,1,'model-limit'),
    'detached':(233,97,106,30,0,2,1,2,0,1,'model-limit'),
    'third-sibling':(323,97,136,60,30,3,1,3,0,1,'model-limit'),
    'foreign-join':(360,198,114,39,9,3,0,3,0,0,'model-limit'),
    'parent-early-exit':(266,97,117,41,11,3,1,3,0,1,'model-limit'),
    'join-other-output':(272,97,119,43,13,3,1,3,0,1,'model-limit'),
    'sibling-foreign-join':(383,97,118,99,69,3,2,4,0,3,'model-limit'),
    'stack-fault':(378,97,118,97,66,3,2,4,0,3,'memory-fault'),
    'flag-wake':(548,123,189,107,129,3,2,4,3,0,'guest-exit'),
    'mutex-transfer':(778,123,368,107,180,3,2,4,3,0,'guest-exit'),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(total,main,worker,nested,sibling,creates,blocked,ids,exits,last,stop) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={3 if success else 0} blocked_joins={blocked} exits={exits} identities={ids}',r.stdout)
                self.assertIn(f'lv2.nested retired={nested} nested_live={int(not success)}',r.stdout)
                self.assertIn(f'lv2.sibling retired={sibling} sibling_live={int(not success and creates==3)}',r.stdout)
                self.assertIn(f'last_context={last}',r.stdout)
                if success:self.assertIn('lv2.exit_status=0',r.stdout)
                else:self.assertNotIn('lv2.exit_status',r.stdout)
    def test_old_profile_does_not_admit_sibling(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-nested-sync');self.assertEqual(r.returncode,1)
        self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout);self.assertIn('retired=233',r.stdout)
        self.assertNotIn('lv2.sibling',r.stdout)
    def test_nested_chain_unchanged_under_new_profile(self):
        r=self.execute(nested_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=331',r.stdout);self.assertIn('lv2.sibling retired=0 sibling_live=0',r.stdout)
    def test_budget_not_join(self):
        r=self.execute(image(),budget=400);self.assertEqual(r.returncode,1)
        self.assertIn('stop=budget',r.stdout);self.assertIn('retired=400',r.stdout)
        self.assertIn('creates=3 joins=0 blocked_joins=2 exits=1',r.stdout)
        self.assertIn('sibling_live=1',r.stdout);self.assertNotIn('lv2.exit_status',r.stdout)
    def test_memory_and_slicing(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(tuple(CASES),MODES)
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 sibling thread memory/scheduler checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
