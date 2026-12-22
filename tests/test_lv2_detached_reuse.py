#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_detached_reuse_fixture import image,MODES
from make_lv2_zombie_master_fixture import image as zombie_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-detached-reuse'
CASES={
    'fresh-reuse':('guest-exit', 1263, (217, 681, 8, 1, 1, 8, 9), (73, 73, 73, 73, 73), (1, 0, 0, 5), (2, 2, 148, 0), 2, 2000000),
    'live-capacity':('model-limit', 1094, (166, 563, 7, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 5, 0, 0), (1, 0, 30, 1), 0, 0),
    'old-master-id':('model-limit', 1062, (150, 547, 7, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 5, 0, 0), (1, 0, 14, 1), 0, 0),
    'stale-first-id':('model-limit', 1186, (200, 621, 8, 1, 1, 7, 8), (73, 73, 73, 73, 73), (1, 5, 0, 0), (2, 1, 88, 1), 1, 1000000),
    'join-detached':('model-limit', 1062, (150, 547, 7, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 5, 0, 0), (1, 0, 14, 1), 0, 0),
    'raw-detached':('model-limit', 1109, (147, 597, 7, 1, 1, 6, 8), (73, 73, 73, 73, 73), (1, 5, 0, 0), (1, 0, 64, 1), 0, 0),
    'foreign-zombie-join':('model-limit', 1102, (147, 590, 7, 1, 1, 6, 8), (73, 73, 73, 73, 73), (1, 5, 0, 0), (1, 0, 57, 1), 0, 0),
    'wrong-flags':('model-limit', 1034, (136, 533, 6, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 5, 0, 0), (0, 0, 0, 0), 0, 0),
    'reuse-limit':('model-limit', 1530, (336, 829, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 4, 296, 0), 4, 4000000),
    'orphan-join-live':('guest-exit', 1150, (178, 607, 7, 2, 1, 7, 8), (73, 73, 73, 73, 73), (1, 0, 1, 4), (1, 1, 74, 0), 1, 1000000),
    'main-exit-live':('model-limit', 1056, (147, 544, 7, 1, 1, 6, 7), (73, 73, 73, 73, 73), (1, 5, 0, 0), (1, 0, 11, 1), 0, 0),
    'invalid-tp':('model-limit', 1120, (147, 608, 7, 1, 1, 6, 8), (73, 73, 73, 73, 73), (1, 5, 0, 0), (1, 0, 75, 1), 0, 0),
    'child-create':('model-limit', 1118, (147, 606, 7, 1, 1, 6, 8), (73, 73, 73, 73, 73), (1, 5, 0, 0), (1, 0, 73, 1), 0, 0),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,zs,ds,sleep,clock) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                main,worker,creates,joins,blocked,exits,ids=stats
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={joins} blocked_joins={blocked} exits={exits} identities={ids}',r.stdout)
                for label,count in zip(('nested','sibling','third_sibling','fourth_sibling','fifth_sibling'),contexts):self.assertIn(f'lv2.{label} retired={count}',r.stdout)
                master,pending,joined,reaped=zs
                self.assertIn(f'lv2.zombies master_exits={master} pending={pending} orphan_joins={joined} process_reaps={reaped}',r.stdout)
                creates,reaped,retired,live=ds
                self.assertIn(f'lv2.detached creates={creates} reaped={reaped} retired={retired} live={live} last_id=0x{0x1000007+creates if creates else 0:x} last_reaped_id=0x{0x1000007+reaped if reaped else 0:x}',r.stdout)
                pending=int(name in ('raw-detached','foreign-zombie-join','invalid-tp','child-create'))
                self.assertIn(f'lv2.sleep enqueued={sleep+pending} completed={sleep} immediate=0 pending={pending}',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_detached(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-fifth-sibling-zombies')
        self.assertEqual(r.returncode,1);self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout)
        self.assertIn('lv2.zombies master_exits=1 pending=5 orphan_joins=0 process_reaps=0',r.stdout)
        self.assertNotIn('lv2.detached',r.stdout)
    def test_zombie_cleanup_unchanged_under_new_profile(self):
        r=self.execute(zombie_image('orphan-teardown'));self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=1009',r.stdout);self.assertIn('lv2.detached creates=0 reaped=0 retired=0 live=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 detached reuse checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
