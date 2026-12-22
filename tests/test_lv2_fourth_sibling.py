#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_fourth_sibling_fixture import image,MODES
from make_lv2_third_sibling_fixture import image as third_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-fourth-sibling-sync'
CASES={
    "priority-main":("model-limit",986,(376,354,5,0,0,0,6),(64,64,64,64),(0,0,5,5,0,0)),
    'atomic-cancel':('guest-exit',1155,(412, 419, 5, 5, 2, 5, 6),(81, 81, 81, 81),(0, 1, 0, 5, 0, 5)),
    'atomic-set':('guest-exit',1141,(410, 415, 5, 5, 2, 5, 6),(79, 79, 79, 79),(1, 0, 0, 5, 5, 0)),
    'bad-priority':('model-limit',419,(97, 169, 4, 0, 1, 1, 5),(63, 60, 30, 0),(0, 0, 0, 0, 0, 0)),
    'cancel-alias':('model-limit',670,(97, 317, 5, 0, 1, 0, 6),(64, 64, 64, 64),(0, 0, 4, 4, 0, 0)),
    'cancel-all':('guest-exit',828,(123, 381, 5, 5, 2, 5, 6),(81, 81, 81, 81),(0, 1, 0, 4, 0, 4)),
    'fifo':('guest-exit',1199,(123, 547, 5, 5, 1, 5, 6),(322, 81, 63, 63),(2, 0, 0, 2, 2, 0)),
    'fifth-refuse':('model-limit',512,(97, 199, 5, 0, 1, 2, 6),(63, 63, 60, 30),(0, 0, 0, 0, 0, 0)),
    'first-first':('guest-exit',606,(123, 231, 5, 5, 2, 5, 6),(63, 63, 63, 63),(0, 0, 0, 0, 0, 0)),
    'fourth-fault':('unsupported-instruction',527,(97, 181, 5, 0, 2, 3, 6),(63, 63, 63, 60),(0, 0, 0, 0, 0, 0)),
    'fourth-first':('guest-exit',606,(123, 231, 5, 5, 2, 5, 6),(63, 63, 63, 63),(0, 0, 0, 0, 0, 0)),
    'output-alias':('model-limit',998,(97, 406, 5, 0, 1, 2, 6),(305, 64, 63, 63),(0, 0, 1, 1, 0, 0)),
    'priority':('guest-exit',1199,(123, 547, 5, 5, 1, 5, 6),(322, 81, 63, 63),(2, 0, 0, 2, 2, 0)),
    'set-all':('guest-exit',816,(123, 377, 5, 5, 2, 5, 6),(79, 79, 79, 79),(1, 0, 0, 4, 4, 0)),
    'single':('guest-exit',1180,(123, 530, 5, 5, 1, 5, 6),(322, 79, 63, 63),(1, 0, 0, 1, 1, 0)),
    'stack-fault':('memory-fault',529,(97, 181, 5, 0, 2, 3, 6),(63, 63, 63, 62),(0, 0, 0, 0, 0, 0)),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,flags) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                main,worker,creates,joins,blocked,exits,ids=stats
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={joins} blocked_joins={blocked} exits={exits} identities={ids}',r.stdout)
                for label,count in zip(('nested','sibling','third_sibling','fourth_sibling'),contexts):self.assertIn(f'lv2.{label} retired={count}',r.stdout)
                sets,cancels,waiters,enqueued,set_woken,cancel_woken=flags
                self.assertIn(f'sets={sets} cancels={cancels} waiters={waiters} enqueued={enqueued} set_woken={set_woken} cancel_woken={cancel_woken}',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_fourth(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-third-sibling-sync')
        self.assertEqual(r.returncode,1);self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout)
        self.assertIn('creates=4',r.stdout);self.assertNotIn('lv2.fourth_sibling',r.stdout)
    def test_three_siblings_unchanged_under_new_profile(self):
        r=self.execute(third_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=710',r.stdout);self.assertIn('lv2.fourth_sibling retired=0 fourth_sibling_live=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 fourth sibling memory/scheduler checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
