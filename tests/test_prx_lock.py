from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lock_fixture import image
from psl1ght_imports import inventory

class LockCli(unittest.TestCase):
    def execute(self,recursive=True,mode='ok'):
        data=image(recursive,mode)
        with tempfile.TemporaryDirectory() as work:
            fn=Path(work)/'own.elf';fn.write_bytes(data)
            r=subprocess.run([BIN,'--lv2-imports',str(fn)],text=True,capture_output=True,timeout=10)
            self.assertEqual(fn.read_bytes(),data)
            return r
    def test_guest_observes_ownership_and_depth(self):
        for rec,calls in ((True,6),(False,5)):
            r=self.execute(rec)
            self.assertEqual(r.returncode,0,r.stdout+r.stderr)
            self.assertIn('prx.imports=4 supported=3',r.stdout);self.assertIn(f'prx.calls={calls}',r.stdout)
            self.assertIn('lv2.exit_status=0',r.stdout)
        self.assertEqual(inventory(image())['runtime_candidates'],3)
    def test_waiters_do_not_fake_timeout_or_success(self):
        r=self.execute(mode='waiters');self.assertEqual(r.returncode,1)
        self.assertIn('stop=model-limit',r.stdout);self.assertIn('prx.fault=sysPrxForUser:0x1573dc3f',r.stdout)
        self.assertNotIn('lv2.exit_status=',r.stdout)
    def test_wrong_library_does_not_lock(self):
        r=self.execute(mode='wrong-module');self.assertEqual(r.returncode,1)
        self.assertIn('prx.unhandled=cellGcmSys:0x1573dc3f',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
