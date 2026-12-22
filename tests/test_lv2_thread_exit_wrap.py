#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_thread_exit_wrap_fixture import image,MODES
from make_lv2_fifth_sibling_fixture import image as fifth_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-fifth-sibling-exit'
CASES={
    'all-wrapper':('guest-exit', 776, (126, 285, 6, 6, 2, 6, 7), (73, 73, 73, 73, 73), (6, 6)),
    'reverse-wrapper':('guest-exit', 776, (126, 285, 6, 6, 2, 6, 7), (73, 73, 73, 73, 73), (6, 6)),
    'mixed-raw':('guest-exit', 726, (126, 275, 6, 6, 2, 6, 7), (63, 63, 63, 63, 73), (1, 1)),
    'wide-value':('guest-exit', 786, (128, 293, 6, 6, 2, 6, 7), (73, 73, 73, 73, 73), (6, 6)),
    'bad-tp':('model-limit', 637, (97, 214, 6, 0, 2, 4, 7), (63, 63, 63, 63, 74), (1, 0)),
    'parent-early':('model-limit', 581, (97, 223, 6, 0, 1, 3, 6), (63, 63, 63, 51, 21), (1, 0)),
    'main-wrapper':('model-limit', 75, (75, 0, 0, 0, 0, 0, 1), (0, 0, 0, 0, 0), (1, 0)),
    'registration-refused':('unhandled-import', 76, (76, 0, 0, 0, 0, 0, 1), (0, 0, 0, 0, 0), (0, 0)),
    'private-wait':('model-limit', 1025, (97, 230, 6, 0, 2, 3, 7), (190, 63, 63, 63, 319), (1, 0)),
    'mutex-owner':('model-limit', 687, (97, 214, 6, 0, 2, 4, 7), (63, 63, 63, 63, 124), (1, 0)),
    'tls-after-exit':('memory-fault', 947, (97, 515, 6, 0, 1, 5, 7), (73, 63, 63, 63, 73), (2, 2)),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,xs) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                main,worker,creates,joins,blocked,exits,ids=stats
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={joins} blocked_joins={blocked} exits={exits} identities={ids}',r.stdout)
                for label,count in zip(('nested','sibling','third_sibling','fourth_sibling','fifth_sibling'),contexts):self.assertIn(f'lv2.{label} retired={count}',r.stdout)
                attempts,completed=xs
                self.assertIn(f'lv2.thread_exit attempts={attempts} completed={completed}',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_wrapper(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-fifth-sibling-sync')
        self.assertEqual(r.returncode,1);self.assertIn('prx.unhandled=sysPrxForUser:0xaff080a4',r.stdout)
        self.assertIn('prx.imports=4 supported=3',r.stdout);self.assertNotIn('lv2.thread_exit',r.stdout)
    def test_raw_exit_unchanged_under_new_profile(self):
        r=self.execute(fifth_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=719',r.stdout);self.assertIn('lv2.thread_exit attempts=0 completed=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 thread exit wrapper checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
