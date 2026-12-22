from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_lwmutex_fixture import image,CREATE
from psl1ght_imports import inventory

class LwMutexCli(unittest.TestCase):
    def execute(self,mode='none',descriptor=False):
        data=image(mode,descriptor)
        with tempfile.TemporaryDirectory() as work:
            fn=Path(work)/'own.elf';fn.write_bytes(data)
            r=subprocess.run([BIN,'--lv2-imports-v1' if descriptor else '--lv2-imports',str(fn)],
                             text=True,capture_output=True,timeout=10)
            self.assertEqual(fn.read_bytes(),data)
            return r
    def test_guest_calls_and_static_catalog(self):
        for v1 in (False,True):
            data=image(descriptor=v1);report=inventory(data)
            self.assertEqual((report['runtime_candidates'],report['runtime_bound']),(1,0))
            item=report['libraries'][1]['imports'][0]
            self.assertEqual((int(item['nid'],16),item['symbol']),(CREATE,'sysLwMutexCreate'))
            r=self.execute(descriptor=v1)
            self.assertEqual(r.returncode,0,r.stdout+r.stderr)
            for s in ('prx.imports=3 supported=1','stop=guest-exit','prx.calls=2','lv2.exit_status=0'):
                self.assertIn(s,r.stdout)
    def test_einval_is_observed_in_guest(self):
        r=self.execute('invalid-attributes');self.assertEqual(r.returncode,0,r.stdout)
        self.assertIn('prx.calls=1',r.stdout);self.assertIn('lv2.exit_status=0',r.stdout)
    def test_faults(self):
        for mode,stop,label in [('invalid-address','memory-fault','prx.fault=sysPrxForUser:0x2f85c0ef'),
            ('reserved-policy','model-limit','prx.fault=sysPrxForUser:0x2f85c0ef'),
            ('wrong-module','unhandled-import','prx.unhandled=cellGcmSys:0x2f85c0ef'),
            ('unimplemented-trylock','unhandled-import','prx.unhandled=sysPrxForUser:0xaeb78725')]:
            with self.subTest(mode=mode):
                r=self.execute(mode);self.assertEqual(r.returncode,1)
                self.assertIn('stop='+stop,r.stdout);self.assertIn(label,r.stdout);self.assertNotIn('lv2.exit_status=',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
