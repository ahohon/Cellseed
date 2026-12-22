from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_destroy_fixture import image
from psl1ght_imports import inventory

class DestroyCli(unittest.TestCase):
    def execute(self,mode):
        data=image(mode)
        with tempfile.TemporaryDirectory() as work:
            fn=Path(work)/'own.elf';fn.write_bytes(data)
            r=subprocess.run([BIN,'--lv2-imports',str(fn)],text=True,capture_output=True,timeout=10)
            self.assertEqual(fn.read_bytes(),data)
            return r
    def test_guest_observes_dead_fresh_and_busy(self):
        r=self.execute('success');self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('stop=guest-exit',r.stdout);self.assertIn('lv2.exit_status=0',r.stdout)
        self.assertIn('prx.calls=7',r.stdout);self.assertIn('prx.imports=4 supported=3',r.stdout)
        self.assertEqual(inventory(image())['runtime_candidates'],3)
    def test_bad_object_no_success(self):
        for mode,reason in [('bad-ptr','memory-fault'),('bad-id','model-limit')]:
            r=self.execute(mode);self.assertEqual(r.returncode,1)
            self.assertIn('stop='+reason,r.stdout);self.assertIn('prx.fault=sysPrxForUser:0xc3476d0c',r.stdout)
            self.assertNotIn('lv2.exit_status=',r.stdout)
    def test_correct_nid_wrong_module(self):
        r=self.execute('wrong-module');self.assertEqual(r.returncode,1);self.assertIn('prx.unhandled=cellGcmSys:0xc3476d0c',r.stdout)

if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
