from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_video_query_fixture import image
from psl1ght_imports import inventory

class VideoCli(unittest.TestCase):
    def execute(self,mode):
        data=image(mode)
        with tempfile.TemporaryDirectory() as work:
            fn=Path(work)/'fixture.elf';fn.write_bytes(data)
            r=subprocess.run([BIN,'--lv2-imports',str(fn)],text=True,capture_output=True,timeout=10)
            self.assertEqual(fn.read_bytes(),data)
            return r
    def test_guest_observes_eight_modes_and_rejection(self):
        r=self.execute('resolution');self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('prx.imports=4 supported=1',r.stdout);self.assertIn('prx.calls=9',r.stdout);self.assertIn('lv2.exit_status=0',r.stdout)
        self.assertEqual(inventory(image())['runtime_candidates'],1);self.assertNotIn('gcm.init=',r.stdout)
    def test_unsupported_video_query_cases(self):
        for mode,stop,label in [('3d','model-limit','prx.fault=cellSysutil:0xe558748d'),('partial','memory-fault','prx.fault=cellSysutil:0xe558748d'),('bad-module','unhandled-import','prx.unhandled=cellGcmSys:0xe558748d')]:
            r=self.execute(mode);self.assertEqual(r.returncode,1);self.assertIn('stop='+stop,r.stdout);self.assertIn(label,r.stdout)
            self.assertNotIn('gcm.init=',r.stdout);self.assertNotIn('lv2.exit_status=',r.stdout)
    def test_accepted_arguments_still_do_not_init_gpu(self):
        for mode,expected in [('gcm','out_writable=1 window32=1 io_ea_1m=1 io_size_1m=1 cmd_within_io=1 io_readable=1 io_writable=1'),
                              ('gcm-hole','out_writable=1 window32=1 io_ea_1m=0 io_size_1m=1 cmd_within_io=1 io_readable=0 io_writable=0'),
                              ('gcm-output','out_writable=0 window32=1 io_ea_1m=1')]:
            r=self.execute(mode);self.assertEqual(r.returncode,1)
            self.assertIn('gcm.init=unimplemented',r.stdout);self.assertIn(expected,r.stdout)
            self.assertIn('stop=unhandled-import',r.stdout);self.assertIn('prx.unhandled=cellGcmSys:0x15bae46b',r.stdout)
            self.assertNotIn('lv2.exit_status=',r.stdout)
    def test_gcm_probe_requires_correct_library(self):
        r=self.execute('gcm-wrong-module');self.assertEqual(r.returncode,1);self.assertIn('prx.unhandled=cellSysutil:0x15bae46b',r.stdout)
        self.assertNotIn('gcm.init=',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
