from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_exithook_fixture import image
from psl1ght_imports import inventory

class HooksCli(unittest.TestCase):
    def execute(self,mode):
        data=image(mode)
        with tempfile.TemporaryDirectory() as work:
            fn=Path(work)/'own.elf';fn.write_bytes(data)
            r=subprocess.run([BIN,'--lv2-imports',str(fn)],text=True,capture_output=True,timeout=10)
            self.assertEqual(fn.read_bytes(),data)
            return r
    def test_guest_registration_is_not_callback_execution(self):
        r=self.execute('success');self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('prx.calls=5',r.stdout);self.assertIn('lv2.exit_status=0',r.stdout)
        self.assertIn('prx.atexitspawn.descriptor=0x181e0',r.stdout)
        self.assertIn('prx.at_Exitspawn.descriptor=0x181e8',r.stdout)
        self.assertEqual(inventory(image())['runtime_candidates'],2)
    def test_invalid_args_and_wrong_module(self):
        for mode,stop,label in [('desc-fault','memory-fault','prx.fault=sysPrxForUser:0x2c847572'),
                ('entry-fault','model-limit','prx.fault=sysPrxForUser:0x2c847572'),
                ('bad-toc','model-limit','prx.fault=sysPrxForUser:0x2c847572'),
                ('wrong-lib','unhandled-import','prx.unhandled=cellGcmSys:0x2c847572')]:
            with self.subTest(mode=mode):
                r=self.execute(mode);self.assertEqual(r.returncode,1)
                self.assertIn('stop='+stop,r.stdout);self.assertIn(label,r.stdout)
                self.assertNotIn('.descriptor=',r.stdout)
    def test_spawn_is_still_unsupported_after_success(self):
        r=self.execute('spawn');self.assertEqual(r.returncode,1)
        self.assertIn('prx.unhandled=sysPrxForUser:0xa2c7ba64',r.stdout)
        self.assertIn('prx.at_Exitspawn.descriptor=0x181e8',r.stdout);self.assertNotIn('lv2.exit_status=',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
