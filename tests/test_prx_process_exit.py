from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_process_exit_fixture import image
from psl1ght_imports import inventory

class ImportedExit(unittest.TestCase):
    def execute(self,status,mode):
        data=image(status,mode)
        with tempfile.TemporaryDirectory() as work:
            fn=Path(work)/'fixture.elf';fn.write_bytes(data)
            r=subprocess.run([BIN,'--lv2-imports',str(fn)],text=True,capture_output=True,timeout=10)
            self.assertEqual(fn.read_bytes(),data)
            assert 'lv2.tty.channel=0 bytes=4 text="END!"' in r.stdout,r.stdout
            return r
    def test_signed_noreturn_via_real_stub(self):
        for status in (0,-1,37,-2147483648,2147483647):
            r=self.execute(status,'success')
            self.assertEqual(r.returncode,0 if not status else 1,r.stdout)
            self.assertIn('stop=guest-exit',r.stdout);self.assertIn('prx.exit=sysPrxForUser:0xe6f2c1e7',r.stdout)
            self.assertIn(f'lv2.exit_status={status}\n',r.stdout);self.assertIn('prx.calls=2',r.stdout)
        self.assertEqual(inventory(image())['runtime_candidates'],3)
    def test_pending_lifecycle_hooks_do_not_succeed(self):
        for mode in ('first-hook','second-hook'):
            r=self.execute(23,mode);self.assertEqual(r.returncode,1)
            self.assertIn('stop=model-limit',r.stdout);self.assertIn('prx.fault=sysPrxForUser:0xe6f2c1e7',r.stdout)
            self.assertIn('prx.exit_blocked=registered-exitspawn-hooks',r.stdout);self.assertNotIn('lv2.exit_status=',r.stdout)
        r=self.execute(0,'null-hook');self.assertEqual(r.returncode,0);self.assertIn('prx.calls=3',r.stdout)
    def test_other_library_does_not_exit(self):
        r=self.execute(0,'wrong-lib');self.assertEqual(r.returncode,1)
        self.assertIn('prx.unhandled=cellGcmSys:0xe6f2c1e7',r.stdout);self.assertNotIn('lv2.exit_status=',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
