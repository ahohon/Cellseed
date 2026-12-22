#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lv2_thread_pair_fixture import image
EXE=Path(sys.argv.pop(1)).resolve()
OBSERVER=Path(sys.argv.pop(1)).resolve()
class Test(unittest.TestCase):
    def execute(self,mode,budget=1000,profile='--lv2-cell-page-thread-pair'):
        raw=image(mode)
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(raw)
            r=subprocess.run([EXE,profile,fn,str(budget)],cwd=d,capture_output=True,text=True,timeout=20)
            self.assertEqual(os.listdir(d),[fn.name]);self.assertEqual(fn.read_bytes(),raw)
        return r
    def test_completion(self):
        r=self.execute('normal')
        self.assertEqual((r.returncode,r.stderr),(0,''))
        self.assertEqual(r.stdout.splitlines(),['prx.imports=3 supported=3',
            'stop=guest-exit pc=0x180c8 opcode=0x44000002 retired=203',
            'lv2.thread_pair main=117 worker=86 creates=1 joins=1 blocked_joins=1 exits=1 identities=2 worker_live=0 main_waiting=0',
            'prx.calls=4','ppu.main_tls_initialized=1','lv2.exit_status=0'])
    def test_unsupported_worker_no_fake_join(self):
        for mode,stop,retired in [('worker-fault','unsupported-instruction',181),('worker-unsupported','unhandled-syscall',183)]:
            r=self.execute(mode);self.assertEqual((r.returncode,r.stderr),(1,''))
            self.assertIn('stop='+stop,r.stdout);self.assertIn('retired='+str(retired),r.stdout)
            self.assertIn('creates=1 joins=0 blocked_joins=1 exits=0 identities=2 worker_live=1 main_waiting=1',r.stdout)
            self.assertNotIn('lv2.exit_status',r.stdout)
            if mode=='worker-unsupported':self.assertIn('lv2.unhandled_id=85',r.stdout)
    def test_create_rejections(self):
        for mode in ('detached','bad-descriptor'):
            r=self.execute(mode);self.assertEqual((r.returncode,r.stderr),(1,''))
            self.assertIn('stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=84',r.stdout)
            self.assertIn('prx.fault=sysPrxForUser:0x24a1ea07',r.stdout)
            self.assertIn('creates=0 joins=0 blocked_joins=0 exits=0 identities=1 worker_live=0 main_waiting=0',r.stdout)
    def test_invalid_tls(self):
        r=self.execute('bad-tls');self.assertEqual((r.returncode,r.stdout),(1,''))
        self.assertIn('unsupported CELL_LV2 TLS template',r.stderr)
        r=self.execute('bad-tls-args');self.assertEqual(r.returncode,1)
        self.assertIn('prx.fault=sysPrxForUser:0x744680a2',r.stdout)
        self.assertIn('ppu.main_tls_initialized=0',r.stdout)
    def test_bad_join_output(self):
        r=self.execute('join-bad-output');self.assertEqual(r.returncode,1)
        self.assertIn('stop=model-limit pc=0x18074 opcode=0x44000002 retired=110',r.stdout)
        self.assertIn('creates=1 joins=0 blocked_joins=0 exits=0 identities=1 worker_live=1 main_waiting=0',r.stdout)
    def test_budget_not_exit(self):
        r=self.execute('normal',140);self.assertEqual(r.returncode,1)
        self.assertIn('stop=budget',r.stdout);self.assertIn('retired=140',r.stdout)
        self.assertIn('creates=1 joins=0 blocked_joins=1 exits=0 identities=2 worker_live=1 main_waiting=1',r.stdout)
        self.assertNotIn('lv2.exit_status',r.stdout)
    def test_default_does_not_create(self):
        r=self.execute('normal',profile='--lv2-cell-page');self.assertEqual(r.returncode,1)
        self.assertIn('prx.unhandled=sysPrxForUser:0x24a1ea07',r.stdout)
        self.assertNotIn('lv2.thread_pair',r.stdout)
    def test_memory_and_slicing(self):
        with tempfile.TemporaryDirectory() as d:
            files=[]
            for mode in ('normal','worker-fault','worker-unsupported','detached'):
                f=Path(d)/(mode+'.elf');f.write_bytes(image(mode));files.append(f)
            r=subprocess.run([OBSERVER,*files],cwd=d,capture_output=True,text=True,timeout=30)
            self.assertEqual((r.returncode,r.stderr),(0,''),r.stdout+r.stderr)
            self.assertRegex(r.stdout,r'^lv2 thread pair memory/schedule checks=[1-9][0-9]+ PASS\n$')
            print(r.stdout.strip())
            self.assertEqual(set(os.listdir(d)),{f.name for f in files})
if __name__=='__main__':unittest.main()
