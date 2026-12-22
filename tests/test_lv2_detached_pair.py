#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_detached_pair_fixture import image,MODES
from make_lv2_detached_reuse_fixture import image as reuse_image
from make_lv2_fifth_sibling_fixture import image as fifth_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-detached-pair'
CASES={
    'pair-exit':('guest-exit', 1581, (519, 615, 8, 1, 1, 8, 9), (73, 73, 73, 73, 73), (1, 0, 0, 5), (2, 2, 164, 0), (16777225, 16777225), (0, 0, 82, 6, 6), (1, 1, 0), 1000000),
    'pair-capacity':('model-limit', 1196, (208, 593, 8, 1, 1, 6, 8), (73, 73, 73, 73, 73), (1, 5, 0, 0), (2, 0, 90, 1), (16777225, 0), (2, 1, 30, 6, 0), (0, 0, 0), 0),
    'reuse-first':('guest-exit', 2044, (895, 697, 9, 1, 1, 9, 10), (73, 73, 73, 73, 73), (1, 0, 0, 5), (3, 3, 251, 0), (16777226, 16777225), (0, 0, 87, 0, 6), (2, 2, 0), 1000000),
    'reuse-second':('guest-exit', 2074, (925, 620, 9, 1, 1, 9, 10), (73, 73, 73, 73, 73), (1, 0, 0, 5), (3, 3, 251, 0), (16777226, 16777224), (0, 0, 164, 6, 0), (2, 2, 0), 1000000),
    'stale-first':('model-limit', 1611, (556, 629, 9, 1, 1, 7, 9), (73, 73, 73, 73, 73), (1, 5, 0, 0), (3, 1, 157, 1), (16777226, 16777224), (2, 1, 61, 0, 0), (1, 0, 1), 0),
    'stale-second':('model-limit', 1641, (586, 594, 9, 1, 1, 7, 9), (73, 73, 73, 73, 73), (1, 5, 0, 0), (3, 1, 157, 1), (16777226, 16777225), (2, 1, 96, 6, 6), (1, 0, 1), 0),
    'foreign-join':('model-limit', 1233, (189, 615, 8, 1, 1, 7, 9), (73, 73, 73, 73, 73), (1, 5, 0, 0), (2, 1, 146, 1), (16777225, 16777224), (1, 1, 64, 6, 0), (1, 0, 1), 0),
    'second-invalid-tp':('model-limit', 1252, (189, 615, 8, 1, 1, 7, 9), (73, 73, 73, 73, 73), (1, 5, 0, 0), (2, 1, 165, 1), (16777225, 16777224), (1, 1, 83, 6, 0), (1, 0, 1), 0),
    'second-raw':('model-limit', 1241, (189, 615, 8, 1, 1, 7, 9), (73, 73, 73, 73, 73), (1, 5, 0, 0), (2, 1, 154, 1), (16777225, 16777224), (1, 1, 72, 6, 0), (1, 0, 1), 0),
    'main-exit-live':('model-limit', 1139, (189, 574, 8, 1, 1, 6, 8), (73, 73, 73, 73, 73), (1, 5, 0, 0), (2, 0, 52, 1), (16777225, 0), (2, 1, 11, 6, 0), (0, 0, 0), 0),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,zs,ds,ids,pair,sleep,clock) in CASES.items():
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
                enqueued,completed,pending=sleep
                self.assertIn(f'lv2.sleep enqueued={enqueued} completed={completed} immediate=0 pending={pending}',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_pair(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-detached-reuse')
        self.assertEqual(r.returncode,1);self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout)
        self.assertIn('lv2.detached creates=1 reaped=0',r.stdout);self.assertNotIn('lv2.detached_pair',r.stdout)
    def test_single_slot_reuse_unchanged_under_new_profile(self):
        r=self.execute(reuse_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=1263',r.stdout);self.assertIn('lv2.detached_pair active=0 second_live=0 second_retired=0',r.stdout)
    def test_no_extra_original_sibling(self):
        r=self.execute(fifth_image('sixth-refuse'));self.assertEqual(r.returncode,1,r.stdout+r.stderr)
        self.assertIn('creates=6',r.stdout);self.assertIn('lv2.detached_pair active=0 second_live=0 second_retired=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 detached pair checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
