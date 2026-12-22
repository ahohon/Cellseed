from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_thread_id_fixture import image,NID
from psl1ght_imports import inventory

class ThreadIdCli(unittest.TestCase):
    def execute(self,mode='success',v1=False):
        data=image(mode,v1)
        with tempfile.TemporaryDirectory() as work:
            fn=Path(work)/'own.elf';fn.write_bytes(data)
            r=subprocess.run([BIN,'--lv2-imports-v1' if v1 else '--lv2-imports',str(fn)],
                             text=True,capture_output=True,timeout=10)
            self.assertEqual(fn.read_bytes(),data)
            return r
    def test_guest_observes_an_id_across_wait_and_heap(self):
        for v1 in (False,True):
            rep=inventory(image(descriptor=v1));self.assertEqual(rep['runtime_candidates'],1)
            item=rep['libraries'][1]['imports'][0];self.assertEqual((int(item['nid'],16),item['symbol']),(NID,'sysThreadGetId'))
            r=self.execute(v1=v1);self.assertEqual(r.returncode,0,r.stdout+r.stderr)
            for x in ('prx.calls=2','lv2.virtual_us=9','lv2.exit_status=0'):self.assertIn(x,r.stdout)
    def test_bad_output(self):
        r=self.execute('bad-pointer');self.assertEqual(r.returncode,1)
        self.assertIn('stop=memory-fault',r.stdout);self.assertIn('prx.fault=sysPrxForUser:0x350d454e',r.stdout)
    def test_no_other_module_binding(self):
        r=self.execute('wrong-module');self.assertEqual(r.returncode,1)
        self.assertIn('prx.unhandled=cellGcmSys:0x350d454e',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
