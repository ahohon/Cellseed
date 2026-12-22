#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_zombie_master_fixture import image,MODES
from make_lv2_thread_exit_wrap_fixture import image as wrapper_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-fifth-sibling-zombies'
CASES={
    'orphan-preserve':('model-limit', 1028, (130, 533, 6, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 5, 0, 0)),
    'orphan-join':('guest-exit', 1064, (166, 533, 6, 6, 1, 6, 7), (73, 73, 73, 73, 73), (1, 0, 5, 0)),
    'orphan-teardown':('guest-exit', 1009, (111, 533, 6, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 0, 0, 5)),
    'orphan-partial':('guest-exit', 1031, (133, 533, 6, 3, 1, 6, 7), (73, 73, 73, 73, 73), (1, 0, 2, 3)),
    'orphan-unknown':('model-limit', 1012, (114, 533, 6, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 5, 0, 0)),
    'orphan-output':('model-limit', 1014, (116, 533, 6, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 5, 0, 0)),
    'orphan-double':('model-limit', 1023, (125, 533, 6, 2, 1, 6, 7), (73, 73, 73, 73, 73), (1, 4, 1, 0)),
    'orphan-before-master':('model-limit', 1613, (666, 582, 6, 0, 0, 5, 7), (73, 73, 73, 73, 73), (0, 0, 0, 0)),
    'live-child':('model-limit', 638, (97, 232, 6, 0, 1, 3, 7), (73, 73, 73, 60, 30), (0, 0, 0, 0)),
    'raw-child':('model-limit', 985, (97, 533, 6, 0, 1, 5, 7), (73, 73, 73, 73, 63), (0, 0, 0, 0)),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,zs) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                main,worker,creates,joins,blocked,exits,ids=stats
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={joins} blocked_joins={blocked} exits={exits} identities={ids}',r.stdout)
                for label,count in zip(('nested','sibling','third_sibling','fourth_sibling','fifth_sibling'),contexts):self.assertIn(f'lv2.{label} retired={count}',r.stdout)
                master,pending,joined,reaped=zs
                self.assertIn(f'lv2.zombies master_exits={master} pending={pending} orphan_joins={joined} process_reaps={reaped}',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_master_with_zombies(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-fifth-sibling-exit')
        self.assertEqual(r.returncode,1);self.assertIn('prx.fault=sysPrxForUser:0xaff080a4',r.stdout)
        self.assertIn('joins=0',r.stdout);self.assertNotIn('lv2.zombies',r.stdout)
    def test_all_joined_wrapper_unchanged_under_new_profile(self):
        r=self.execute(wrapper_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=776',r.stdout);self.assertIn('lv2.zombies master_exits=0 pending=0 orphan_joins=0 process_reaps=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 zombie master checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
