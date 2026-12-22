#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_detached_quartet_fixture import image,MODES
from make_lv2_detached_trio_fixture import image as trio_image
from make_lv2_fifth_sibling_fixture import image as fifth_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-detached-quartet'
CASES={
    'quartet-exit':('guest-exit', 2445, (615, 766, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 932, 0), (16777227, 16777227), (0, 0, 233, 8, 8), (0, 0, 233), (0, 0, 233), (1, 1, 0), 1000000, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'quartet-capacity':('model-limit', 1478, (280, 653, 10, 1, 1, 6, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 300, 1), (16777227, 0), (4, 1, 90, 8, 0), (4, 1, 60), (4, 1, 30), (0, 0, 0), 0, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'joinable-capacity':('model-limit', 1478, (280, 653, 10, 1, 1, 6, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 300, 1), (16777227, 0), (4, 1, 90, 8, 0), (4, 1, 60), (4, 1, 30), (0, 0, 0), 0, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'stale-master':('model-limit', 1398, (264, 637, 10, 1, 1, 6, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 236, 1), (16777227, 0), (4, 1, 74, 8, 0), (4, 1, 44), (4, 1, 14), (0, 0, 0), 0, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'detached-join-fourth':('model-limit', 1398, (264, 637, 10, 1, 1, 6, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 236, 1), (16777227, 0), (4, 1, 74, 8, 0), (4, 1, 44), (4, 1, 14), (0, 0, 0), 0, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'fourth-foreign-join':('model-limit', 1595, (261, 687, 10, 1, 1, 6, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 436, 1), (16777227, 0), (4, 1, 124, 8, 0), (4, 1, 94), (4, 1, 64), (1, 0, 1), 0, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'fourth-invalid-tp':('model-limit', 2092, (261, 766, 10, 1, 1, 9, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 3, 933, 1), (16777227, 16777226), (1, 0, 233, 8, 7), (1, 0, 233), (1, 1, 234), (1, 0, 1), 0, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'fourth-raw':('model-limit', 2081, (261, 766, 10, 1, 1, 9, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 3, 922, 1), (16777227, 16777226), (1, 0, 233, 8, 7), (1, 0, 233), (1, 1, 223), (1, 0, 1), 0, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'main-exit-live':('model-limit', 1383, (261, 634, 10, 1, 1, 6, 10), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 0, 224, 1), (16777227, 0), (4, 1, 71, 8, 0), (4, 1, 41), (4, 1, 11), (0, 0, 0), 0, (0, 0, 0, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'pair-flag':('guest-exit', 2683, (821, 766, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 964, 0), (16777227, 16777227), (0, 0, 233, 8, 8), (0, 0, 249), (0, 0, 249), (1, 1, 0), 1000000, (0, 2, 2, 0, 0), (0, 0, 0, 0, 0, 0, 0)),
    'pair-cancel':('guest-exit', 2691, (825, 766, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 968, 0), (16777227, 16777227), (0, 0, 233, 8, 8), (0, 0, 251), (0, 0, 251), (1, 1, 0), 1000000, (0, 2, 0, 2, 0), (0, 0, 0, 0, 0, 0, 0)),
    'pair-timeout':('guest-exit', 2506, (640, 766, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 968, 0), (16777227, 16777227), (0, 0, 233, 8, 8), (0, 0, 251), (0, 0, 251), (1, 1, 0), 1000000, (0, 2, 0, 0, 2), (0, 0, 0, 0, 0, 0, 0)),
    'mutex-transfer':('guest-exit', 2786, (643, 1019, 10, 1, 1, 10, 11), (73, 73, 73, 73, 73), (1, 0, 0, 5), (4, 4, 1245, 0), (16777227, 16777227), (0, 0, 233, 8, 8), (0, 0, 233), (0, 0, 293), (1, 1, 0), 1000000, (0, 0, 0, 0, 0), (1, 2, 2, 0, 1, 1, 1)),
    'mutex-owner-exit':('model-limit', 2151, (289, 766, 10, 1, 1, 9, 11), (73, 73, 73, 73, 73), (1, 5, 0, 0), (4, 3, 964, 1), (16777227, 16777226), (1, 0, 233, 8, 7), (1, 0, 233), (1, 1, 265), (1, 0, 1), 0, (0, 0, 0, 0, 0), (1, 1, 0, 0, 0, 0, 0)),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,zs,ds,ids,pair,trio,quad,sleep,clock,flag,mutex) in CASES.items():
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
                mu_creates,mu_locks,mu_unlocks,mu_waiters,mu_enqueued,mu_transfers,mu_reaped=mutex
                self.assertIn(f'lv2.pair_mutex creates={mu_creates} locks={mu_locks} unlocks={mu_unlocks} destroys=0 waiters={mu_waiters} enqueued={mu_enqueued} transfers={mu_transfers}',r.stdout)
                pending,enqueued,woken,cancel,timeouts=flag
                self.assertIn(f'waiters={pending} enqueued={enqueued} set_woken={woken} cancel_woken={cancel} timeouts={timeouts}',r.stdout)
                enqueued,completed,pending=sleep
                self.assertIn(f'lv2.sleep enqueued={enqueued} completed={completed} immediate=0 pending={pending}',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_quartet(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-detached-trio')
        self.assertEqual(r.returncode,1);self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout)
        self.assertIn('lv2.detached creates=3 reaped=0',r.stdout);self.assertNotIn('lv2.detached_quartet',r.stdout)
    def test_trio_reuse_unchanged_under_new_profile(self):
        r=self.execute(trio_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=2164',r.stdout);self.assertIn('lv2.detached_quartet active=0 fourth_live=0 fourth_retired=0',r.stdout)
    def test_no_extra_original_sibling(self):
        r=self.execute(fifth_image('sixth-refuse'));self.assertEqual(r.returncode,1,r.stdout+r.stderr)
        self.assertIn('creates=6',r.stdout);self.assertIn('lv2.detached_quartet active=0 fourth_live=0 fourth_retired=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 detached quartet checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
