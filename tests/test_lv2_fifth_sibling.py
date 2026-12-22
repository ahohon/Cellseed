#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_fifth_sibling_fixture import image,MODES
from make_lv2_fourth_sibling_fixture import image as fourth_image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
PROFILE='--lv2-cell-page-thread-fifth-sibling-sync'
CASES={
    'fifth-first':('guest-exit', 719, (126, 278, 6, 6, 2, 6, 7), (63, 63, 63, 63, 63), (0, 0, 0, 0, 0, 0, 0), 0, 0),
    'first-first':('guest-exit', 719, (126, 278, 6, 6, 2, 6, 7), (63, 63, 63, 63, 63), (0, 0, 0, 0, 0, 0, 0), 0, 0),
    'bad-priority':('model-limit', 518, (97, 205, 5, 0, 1, 2, 6), (63, 63, 60, 30, 0), (0, 0, 0, 0, 0, 0, 0), 0, 0),
    'sixth-refuse':('model-limit', 611, (97, 235, 6, 0, 1, 3, 7), (63, 63, 63, 60, 30), (0, 0, 0, 0, 0, 0, 0), 0, 0),
    'fifth-fault':('unsupported-instruction', 626, (97, 217, 6, 0, 2, 4, 7), (63, 63, 63, 63, 60), (0, 0, 0, 0, 0, 0, 0), 0, 0),
    'stack-fault':('memory-fault', 628, (97, 217, 6, 0, 2, 4, 7), (63, 63, 63, 63, 62), (0, 0, 0, 0, 0, 0, 0), 0, 0),
    'fifo':('guest-exit', 1282, (126, 564, 6, 6, 1, 6, 7), (322, 81, 63, 63, 63), (2, 0, 0, 2, 2, 0, 0), 0, 0),
    'priority':('guest-exit', 1282, (126, 564, 6, 6, 1, 6, 7), (322, 81, 63, 63, 63), (2, 0, 0, 2, 2, 0, 0), 0, 0),
    'set-all':('guest-exit', 945, (126, 424, 6, 6, 2, 6, 7), (79, 79, 79, 79, 79), (1, 0, 0, 5, 5, 0, 0), 0, 0),
    'cancel-all':('guest-exit', 959, (126, 428, 6, 6, 2, 6, 7), (81, 81, 81, 81, 81), (0, 1, 0, 5, 0, 5, 0), 0, 0),
    'cancel-alias':('model-limit', 770, (97, 353, 6, 0, 1, 0, 7), (64, 64, 64, 64, 64), (0, 0, 5, 5, 0, 0, 0), 0, 0),
    'single':('guest-exit', 1263, (126, 547, 6, 6, 1, 6, 7), (322, 79, 63, 63, 63), (1, 0, 0, 1, 1, 0, 0), 0, 0),
    'atomic-set':('guest-exit', 1306, (449, 462, 6, 6, 2, 6, 7), (79, 79, 79, 79, 79), (1, 0, 0, 6, 6, 0, 0), 0, 0),
    'atomic-cancel':('guest-exit', 1322, (451, 466, 6, 6, 2, 6, 7), (81, 81, 81, 81, 81), (0, 1, 0, 6, 0, 6, 0), 0, 0),
    'output-alias':('model-limit', 1067, (97, 412, 6, 0, 1, 3, 7), (305, 64, 63, 63, 63), (0, 0, 1, 1, 0, 0, 0), 0, 0),
    'priority-main':('model-limit', 1122, (412, 390, 6, 0, 0, 0, 7), (64, 64, 64, 64, 64), (0, 0, 6, 6, 0, 0, 0), 0, 0),
    'timeout-all':('guest-exit', 949, (126, 418, 6, 6, 2, 6, 7), (81, 81, 81, 81, 81), (0, 0, 0, 5, 0, 0, 5), 0, 100),
    'atomic-timeout':('guest-exit', 1312, (451, 456, 6, 6, 2, 6, 7), (81, 81, 81, 81, 81), (0, 0, 0, 6, 0, 0, 6), 0, 100),
    'sleep-last':('guest-exit', 724, (126, 278, 6, 6, 2, 6, 7), (63, 63, 63, 63, 68), (0, 0, 0, 0, 0, 0, 0), 1, 1000000),
}
class Test(unittest.TestCase):
    def execute(self,raw,budget=5000,profile=PROFILE):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_exact_cases(self):
        for name,(stop,total,stats,contexts,flags,sleep,clock) in CASES.items():
            with self.subTest(name=name):
                r=self.execute(image(name));success=stop=='guest-exit'
                self.assertEqual((r.returncode,r.stderr),(0 if success else 1,''),r.stdout)
                self.assertIn(f'stop={stop}',r.stdout);self.assertIn(f'retired={total}',r.stdout)
                main,worker,creates,joins,blocked,exits,ids=stats
                self.assertIn(f'lv2.thread_pair main={main} worker={worker} creates={creates} joins={joins} blocked_joins={blocked} exits={exits} identities={ids}',r.stdout)
                for label,count in zip(('nested','sibling','third_sibling','fourth_sibling','fifth_sibling'),contexts):self.assertIn(f'lv2.{label} retired={count}',r.stdout)
                sets,cancels,waiters,enqueued,set_woken,cancel_woken,timeouts=flags
                self.assertIn(f'sets={sets} cancels={cancels} waiters={waiters} enqueued={enqueued} set_woken={set_woken} cancel_woken={cancel_woken} timeouts={timeouts}',r.stdout)
                self.assertIn(f'completed={sleep}',r.stdout)
                if clock:self.assertIn(f'lv2.virtual_us={clock}',r.stdout)
                else:self.assertNotIn('lv2.virtual_us=',r.stdout)
                self.assertEqual('lv2.exit_status=0' in r.stdout,success)
    def test_old_profile_does_not_admit_fifth(self):
        r=self.execute(image(),profile='--lv2-cell-page-thread-fourth-sibling-sync')
        self.assertEqual(r.returncode,1);self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout)
        self.assertIn('creates=5',r.stdout);self.assertNotIn('lv2.fifth_sibling',r.stdout)
    def test_four_siblings_unchanged_under_new_profile(self):
        r=self.execute(fourth_image());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('retired=606',r.stdout);self.assertIn('lv2.fifth_sibling retired=0 fifth_sibling_live=0',r.stdout)
    def test_memory_slicing_and_atomic_rollback(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            self.assertEqual(set(CASES),set(MODES))
            for mode in MODES:
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=60)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 fifth sibling memory/scheduler checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip());self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
