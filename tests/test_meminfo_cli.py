from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_meminfo_fixture import image
class MeminfoCli(unittest.TestCase):
    def run_elf(self,bad=False,raw=False):
        with tempfile.TemporaryDirectory() as work:
            fn=Path(work)/'own.elf';fn.write_bytes(image(bad))
            return subprocess.run([BIN,'--elf' if raw else '--lv2',str(fn)],capture_output=True,text=True,timeout=10)
    def test_guest_observes_real_deltas(self):
        r=self.run_elf();self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('stop=guest-exit',r.stdout);self.assertIn('lv2.exit_status=0',r.stdout)
    def test_partial_struct_is_not_success(self):
        r=self.run_elf(True);self.assertEqual(r.returncode,1)
        self.assertIn('stop=memory-fault',r.stdout);self.assertNotIn('lv2.exit_status=',r.stdout)
    def test_raw_mode_traps_the_first_sc(self):
        r=self.run_elf(raw=True);self.assertIn('stop=syscall pc=0x1008',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
