#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_detached_trio_fixture import image,MODES
from make_lv2_detached_pair_fixture import image as pair_image
from make_lv2_fifth_sibling_fixture import image as fifth_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-detached-trio'
CASES={
    'trio-exit':('guest-exit', 2164, (567, 766, 9, 1, 1, 9, 10), (73, 73, 73, 73, 73), (1, 0, 0, 5), (3, 3, 699, 0), (16777226, 16777226), (0, 0, 233, 7, 7), (0, 0, 233), (1, 1, 0), 1000000, (0, 0, 0, 0, 0)),
    'trio-capacity':('model-limit', 1322, (244, 623, 9, 1, 1, 6, 9), (73, 73, 73, 73, 73), (1, 5, 0, 0), (3, 0, 180, 1), (16777226, 0), (3, 1, 60, 7, 0), (3, 1, 30), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'reuse-first':('guest-exit', 2906, (1066, 999, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 942, 0), (16777227, 16777226), (0, 0, 238, 0, 7), (0, 0, 238), (3, 3, 0), 1000000, (0, 0, 0, 0, 0)),
    'reuse-second':('guest-exit', 2936, (1096, 771, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 942, 0), (16777227, 16777224), (0, 0, 466, 6, 0), (0, 0, 238), (3, 3, 0), 1000000, (0, 0, 0, 0, 0)),
    'reuse-third':('guest-exit', 2966, (1126, 771, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 942, 0), (16777227, 16777225), (0, 0, 238, 7, 6), (0, 0, 466), (3, 3, 0), 1000000, (0, 0, 0, 0, 0)),
    'stale-first':('model-limit', 1982, (715, 780, 10, 1, 1, 7, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 1, 369, 1), (16777227, 16777224), (3, 1, 61, 0, 0), (3, 1, 61), (2, 0, 2), 0, (0, 0, 0, 0, 0)),
    'stale-second':('model-limit', 2012, (745, 594, 10, 1, 1, 7, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 1, 369, 1), (16777227, 16777225), (3, 1, 247, 6, 6), (3, 1, 61), (2, 0, 2), 0, (0, 0, 0, 0, 0)),
    'stale-third':('model-limit', 2042, (775, 594, 10, 1, 1, 7, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 1, 369, 1), (16777227, 16777226), (3, 1, 61, 7, 7), (3, 1, 247), (2, 0, 2), 0, (0, 0, 0, 0, 0)),
    'foreign-join-third':('model-limit', 1405, (225, 657, 9, 1, 1, 6, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (3, 0, 282, 1), (16777226, 0), (3, 1, 94, 7, 0), (3, 1, 64), (1, 0, 1), 0, (0, 0, 0, 0, 0)),
    'third-invalid-tp':('model-limit', 1823, (225, 766, 9, 1, 1, 8, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (3, 2, 700, 1), (16777226, 16777225), (1, 0, 233, 7, 6), (1, 1, 234), (1, 0, 1), 0, (0, 0, 0, 0, 0)),
    'third-raw':('model-limit', 1812, (225, 766, 9, 1, 1, 8, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (3, 2, 689, 1), (16777226, 16777225), (1, 0, 233, 7, 6), (1, 1, 223), (1, 0, 1), 0, (0, 0, 0, 0, 0)),
    'main-exit-live':('model-limit', 1246, (225, 604, 9, 1, 1, 6, 9), (73, 73, 73, 73, 73), (1, 5, 0, 0), (3, 0, 123, 1), (16777226, 0), (3, 1, 41, 7, 0), (3, 1, 11), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'third-flag':('guest-exit', 2385, (772, 766, 9, 1, 1, 9, 10), (73, 73, 73, 73, 73), (1, 0, 0, 5), (3, 3, 715, 0), (16777226, 16777226), (0, 0, 233, 7, 7), (0, 0, 249), (1, 1, 0), 1000000, (0, 1, 1, 0, 0)),
    'third-cancel':('guest-exit', 2391, (776, 766, 9, 1, 1, 9, 10), (73, 73, 73, 73, 73), (1, 0, 0, 5), (3, 3, 717, 0), (16777226, 16777226), (0, 0, 233, 7, 7), (0, 0, 251), (1, 1, 0), 1000000, (0, 1, 0, 1, 0)),
    'third-timeout':('guest-exit', 2206, (591, 766, 9, 1, 1, 9, 10), (73, 73, 73, 73, 73), (1, 0, 0, 5), (3, 3, 717, 0), (16777226, 16777226), (0, 0, 233, 7, 7), (0, 0, 251), (1, 1, 0), 1000000, (0, 1, 0, 0, 1)),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,zs,ds,ids,pair,trio,sleep,clock,flag) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                main,worker,creates,joins,blocked,exits,identities=stats
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={joins} blocked_joins={blocked} exits={exits} identities={identities}',r.stdout)
                for label,count in zip(('nested','sibling','third_sibling','fourth_sibling','fifth_sibling'),contexts):self.assertIn(f'lv2.{label} retired={count}',r.stdout)
                master,pending,joined,reaped=zs
                self.assertIn(f'lv2.zombies master_exits={master} pending={pending} orphan_joins={joined} process_reaps={reaped}',r.stdout)
                creates,reaped,retired,live=ds;lastid,lastreaped=ids
                self.assertIn(f'lv2.detached creates={creates} reaped={reaped} retired={retired} live={live} last_id=0x{lastid:x} last_reaped_id=0x{lastreaped:x}',r.stdout)
                active,second,second_retired,last_slot,last_reaped_slot=pair
                self.assertIn(f'lv2.detached_pair active={active} second_live={second} second_retired={second_retired} last_slot={last_slot} last_reaped_slot={last_reaped_slot}',r.stdout)
                active,third,third_retired=trio
                self.assertIn(f'lv2.detached_trio active={active} third_live={third} third_retired={third_retired}',r.stdout)
                pending,enqueued,woken,cancel,timeouts=flag
                self.assertIn(f'waiters={pending} enqueued={enqueued} set_woken={woken} cancel_woken={cancel} timeouts={timeouts}',r.stdout)
                enqueued,completed,pending=sleep
                self.assertIn(f'lv2.sleep enqueued={enqueued} completed={completed} immediate=0 pending={pending}',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_trio(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-detached-pair')
        self.assertEqual(r.returncode,1);self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout)
        self.assertIn('lv2.detached creates=2 reaped=0',r.stdout);self.assertNotIn('lv2.detached_trio',r.stdout)
    def test_pair_reuse_unchanged_under_new_profile(self):
        r=self.execute(pair_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=1581',r.stdout);self.assertIn('lv2.detached_trio active=0 third_live=0 third_retired=0',r.stdout)
    def test_no_extra_original_sibling(self):
        r=self.execute(fifth_image('sixth-refuse'));self.assertEqual(r.returncode,1,r.stdout+r.stderr)
        self.assertIn('creates=6',r.stdout);self.assertIn('lv2.detached_trio active=0 third_live=0 third_retired=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 detached trio checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
