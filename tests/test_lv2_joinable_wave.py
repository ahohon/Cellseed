#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_joinable_wave_fixture import image,MODES
from make_lv2_detached_quartet_fixture import image as quartet_image
from make_lv2_fifth_sibling_fixture import image as fifth_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-joinable-wave'
CASES={
    'wave-normal':('guest-exit', 2632, (669, 764, 11, 2, 2, 11, 12), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 924, 0), (16777227, 16777227), (0, 0, 231, 8, 8), (0, 0, 231), (0, 0, 231), (1, 1, 141, 0, 9, 141), (16777228, 175), (1, 1, 0), 1000000, (0, 0, 0, 0, 0)),
    'wave-cancel':('guest-exit', 2838, (697, 764, 11, 2, 2, 11, 12), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 960, 0), (16777227, 16777227), (0, 0, 231, 8, 8), (0, 0, 249), (0, 0, 249), (1, 1, 283, 0, 9, 283), (16777228, 175), (2, 2, 0), 2000000, (0, 2, 0, 2, 0)),
    'wave-after-detached':('guest-exit', 2637, (674, 905, 11, 2, 2, 11, 12), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 924, 0), (16777227, 16777227), (0, 0, 231, 8, 8), (0, 0, 231), (0, 0, 231), (1, 1, 141, 0, 0, 0), (16777228, 175), (2, 2, 0), 2000000, (0, 0, 0, 0, 0)),
    'wave-join-after-exit':('guest-exit', 3083, (1120, 764, 11, 2, 1, 11, 12), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 924, 0), (16777227, 16777227), (0, 0, 231, 8, 8), (0, 0, 231), (0, 0, 231), (1, 1, 141, 0, 9, 141), (16777228, 175), (1, 1, 0), 1000000, (0, 0, 0, 0, 0)),
    'wave-capacity':('model-limit', 1660, (312, 683, 11, 1, 1, 6, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 420, 1), (16777227, 0), (4, 1, 120, 8, 0), (4, 1, 90), (4, 1, 60), (1, 0, 30, 1, 9, 30), (16777228, 0), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'wave-early':('model-limit', 1330, (252, 623, 9, 1, 1, 6, 9), (73, 73, 73, 73, 73), (1, 5, 0, 0), (3, 0, 180, 1), (16777226, 0), (3, 1, 60, 7, 0), (3, 1, 30), (3, 0, 0), (0, 0, 0, 0, 0, 0), (0, 0), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'wave-detached-refuse':('model-limit', 1480, (282, 653, 10, 1, 1, 6, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 300, 1), (16777227, 0), (4, 1, 90, 8, 0), (4, 1, 60), (4, 1, 30), (0, 0, 0, 0, 0, 0), (0, 0), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'wave-stale-master':('model-limit', 1564, (296, 667, 11, 1, 1, 6, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 356, 1), (16777227, 0), (4, 1, 104, 8, 0), (4, 1, 74), (4, 1, 44), (1, 0, 14, 1, 9, 14), (16777228, 0), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'wave-stale-detached':('model-limit', 2199, (306, 764, 11, 2, 2, 9, 12), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 2, 854, 1), (16777227, 16777225), (2, 0, 231, 8, 6), (2, 1, 211), (2, 1, 181), (1, 1, 141, 0, 9, 141), (16777228, 175), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'wave-foreign':('model-limit', 1662, (295, 687, 11, 1, 2, 6, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 436, 1), (16777227, 0), (4, 1, 124, 8, 0), (4, 1, 94), (4, 1, 64), (1, 0, 33, 1, 9, 33), (16777228, 0), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'wave-invalid-tp':('model-limit', 2171, (295, 764, 11, 1, 2, 8, 12), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 2, 836, 1), (16777227, 16777225), (2, 0, 231, 8, 6), (2, 1, 202), (2, 1, 172), (1, 0, 142, 1, 9, 142), (16777228, 0), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
    'wave-join-other-output':('model-limit', 1570, (297, 668, 11, 1, 1, 6, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 360, 1), (16777227, 0), (4, 1, 105, 8, 0), (4, 1, 75), (4, 1, 45), (1, 0, 15, 1, 9, 15), (16777228, 0), (0, 0, 0), 0, (0, 0, 0, 0, 0)),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,zs,ds,ids,pair,trio,quad,wave,waveid,sleep,clock,flag) in CASES.items():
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
                active,fourth,fourth_retired=quad
                self.assertIn(f'lv2.detached_quartet active={active} fourth_live={fourth} fourth_retired={fourth_retired}',r.stdout)
                creates,joined,retired,live,slot,tail=wave;wid,val=waveid
                self.assertIn(f'lv2.joinable_wave creates={creates} joined={joined} retired={retired} live={live} id=0x{wid:x} exit_value=0x{val:x} slot={slot} tail_retired={tail}',r.stdout)
                pending,enqueued,woken,cancel,timeouts=flag
                self.assertIn(f'waiters={pending} enqueued={enqueued} set_woken={woken} cancel_woken={cancel} timeouts={timeouts}',r.stdout)
                enqueued,completed,pending=sleep
                self.assertIn(f'lv2.sleep enqueued={enqueued} completed={completed} immediate=0 pending={pending}',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_wave(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-detached-quartet')
        self.assertEqual(r.returncode,1);self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout)
        self.assertIn('lv2.detached creates=4 reaped=0',r.stdout);self.assertNotIn('lv2.joinable_wave',r.stdout)
    def test_quartet_unchanged_under_new_profile(self):
        r=self.execute(quartet_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=2445',r.stdout);self.assertIn('lv2.joinable_wave creates=0 joined=0 retired=0 live=0',r.stdout)
    def test_no_extra_original_sibling(self):
        r=self.execute(fifth_image('sixth-refuse'));self.assertEqual(r.returncode,1,r.stdout+r.stderr)
        self.assertIn('creates=6',r.stdout);self.assertIn('lv2.joinable_wave creates=0 joined=0 retired=0 live=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 joinable wave checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
