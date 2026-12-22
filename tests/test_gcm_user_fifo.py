from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_gcm_user_fixture import image
from make_video_query_fixture import image as probe
class UserFifoCli(unittest.TestCase):
    def runelf(self,data,mode='--gcm-user-fifo',budget=None):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(data)
            p=subprocess.run([BIN,mode,str(fn)]+([] if budget is None else [str(budget)]),
                             capture_output=True,text=True,timeout=10)
            self.assertEqual(fn.read_bytes(),data)
            return p
    def test_guest_observes_two_real_ref_transitions(self):
        for val in (0x12345678,0,0xffffffff,0x9a71cde0):
            p=self.runelf(image(value=val));self.assertEqual(p.returncode,0,p.stdout+p.stderr)
            self.assertIn('gcm.profile=user-fifo-fixture default_init=0',p.stdout)
            self.assertIn(f'gcm.fifo.get=0x14 ref=0x{val ^ 0xa5a5a5a5:x} set_ref_packets=2 nops=1 publishes=2 prx.calls=4',p.stdout)
            self.assertIn('lv2.exit_status=0',p.stdout)
    def test_no_put_no_work_and_budget(self):
        p=self.runelf(image('no-publish'));self.assertEqual(p.returncode,0,p.stdout+p.stderr)
        self.assertIn('get=0x0 ref=0xffffffff set_ref_packets=0 nops=0 publishes=0',p.stdout)
        q=self.runelf(image(),budget=1);self.assertEqual(q.returncode,1)
        self.assertIn('stop=budget',q.stdout);self.assertIn('retired=1',q.stdout);self.assertNotIn('lv2.exit_status=',q.stdout)
    def test_invalid_submissions_never_publish_the_bad_batch(self):
        for mode,why,get in [('partial','partial-packet',0),('bad-method','unsupported-packet',0),
          ('bad-batch','unsupported-packet',0),('bad-put','put-range',0),('large-put','put-range',0),
          ('reverse-put','put-range',8),('forge-get','device-owned-control-write',0),('forge-ref','device-owned-control-write',0)]:
            p=self.runelf(image(mode));self.assertEqual(p.returncode,1,p.stdout)
            self.assertIn('gcm.fault='+why,p.stdout);self.assertIn(f'gcm.fifo.get=0x{get:x}',p.stdout)
            self.assertNotIn('lv2.exit_status=',p.stdout)
    def test_mapped_queries_are_not_generic_firmware(self):
        for mode,why in [('init','prx.unhandled=cellGcmSys:0x15bae46b'),('wrong-module','prx.unhandled=sysPrxForUser:0xa547adde'),
                         ('unmapped','stop=unmapped-io-ea'),('bad-output','stop=memory-fault'),
                         ('control-alias','stop=control-alias'),('free','lv2.unhandled_id=349'),('bad-sync','stop=unsupported-instruction')]:
            p=self.runelf(image(mode));self.assertEqual(p.returncode,1);self.assertIn(why,p.stdout)
            self.assertNotIn('lv2.exit_status=',p.stdout)
        p=self.runelf(image(),'--lv2-imports');self.assertEqual(p.returncode,1);self.assertIn('prx.unhandled=cellGcmSys:0xa547adde',p.stdout)
        q=self.runelf(probe('gcm'),'--lv2-imports');self.assertEqual(q.returncode,1)
        self.assertIn('gcm.init=unimplemented',q.stdout);self.assertIn('prx.unhandled=cellGcmSys:0x15bae46b',q.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
