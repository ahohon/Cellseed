#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_nested_thread_fixture import image,MODES
from make_lv2_thread_pair_fixture import image as pair_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-nested-sync'
# total, main, worker, nested, creates, blocked, ids, last context, stop
CASES={
    'normal':(331,117,107,107,2,2,3,0,'guest-exit'),
    'early-exit':(453,117,257,79,2,1,3,0,'guest-exit'),
    'nested-fault':(286,97,86,103,2,2,3,2,'unsupported-instruction'),
    'bad-descriptor':(171,97,74,0,1,1,2,1,'model-limit'),
    'detached':(171,97,74,0,1,1,2,1,'model-limit'),
    'foreign-join':(254,165,81,8,2,0,2,0,'model-limit'),
    'parent-early-exit':(193,97,85,11,2,1,2,1,'model-limit'),
    'third-level':(268,97,86,85,2,2,3,2,'model-limit'),
    'sibling':(231,97,104,30,2,1,2,1,'model-limit'),
    'join-output':(197,97,87,13,2,1,2,1,'model-limit'),
    'nested-foreign-join':(251,97,86,68,2,2,3,2,'model-limit'),
    'stack-fault':(248,97,86,65,2,2,3,2,'memory-fault'),
    'flag-wake':(364,117,134,113,2,2,3,0,'guest-exit'),
    'mutex-transfer':(599,117,318,164,2,2,3,0,'guest-exit'),
    'flag-two-refuse':(169,109,60,0,1,0,2,1,'model-limit'),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(total,main,worker,nested,creates,blocked,ids,last,stop) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={2 if success else 0} blocked_joins={blocked} exits={2 if success else 0} identities={ids}',r.stdout)
                self.assertIn(f'lv2.nested retired={nested} nested_live={int(not success and creates==2)}',r.stdout)
                self.assertIn(f'last_context={last}',r.stdout)
                if success:self.assertIn('lv2.exit_status=0',r.stdout)
                else:self.assertNotIn('lv2.exit_status',r.stdout)
    def test_old_profile_does_not_admit_nested(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-pair-sync');self.assertEqual(r.returncode,1)
        self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout);self.assertIn('retired=171',r.stdout)
        self.assertNotIn('lv2.nested',r.stdout)
    def test_single_worker_unchanged_in_nested_profile(self):
        r=self.execute(pair_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=203',r.stdout);self.assertIn('lv2.nested retired=0 nested_live=0',r.stdout)
    def test_budget_not_join(self):
        r=self.execute(image(),budget=200);self.assertEqual(r.returncode,1)
        self.assertIn('stop=budget',r.stdout);self.assertIn('retired=200',r.stdout)
        self.assertIn('creates=2 joins=0 blocked_joins=2 exits=0',r.stdout)
        self.assertIn('nested_live=1 worker_waiting=1',r.stdout)
        self.assertNotIn('lv2.exit_status',r.stdout)
    def test_memory_and_slicing(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(tuple(CASES),MODES)
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 nested thread memory/scheduler checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
