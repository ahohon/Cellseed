from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_large_tty_fixture import image,CAP,CHUNK
from make_tty_fixture import image as old_image

class LargeTtyCli(unittest.TestCase):
    def invoke(self,data,mode):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'own.elf';path.write_bytes(data)
            r=subprocess.run([BIN,mode,str(path)],cwd=d,capture_output=True,timeout=30)
            # Compare actual entry names, not reconstructed full paths:
            # MSYS2 Windows pathlib may use different separators for iterdir.
            self.assertEqual(os.listdir(d), ['own.elf']);self.assertEqual(path.read_bytes(),data)
            self.assertFalse(r.stderr);self.assertLess(len(r.stdout),2048);return r
    def test_exact_capacity_and_over_one(self):
        for mode,rc in (('cap',0),('over-one',1)):
            with self.subTest(mode=mode):
                r=self.invoke(image(mode),'--lv2-tty-large');self.assertEqual(r.returncode,rc,r.stdout)
                self.assertIn(f'lv2.tty.channel=1 bytes={CAP} '.encode(),r.stdout)
                self.assertIn(f' omitted={CAP-256}'.encode(),r.stdout)
                if rc:
                    self.assertIn(b'stop=model-limit ',r.stdout);self.assertIn(f'lv2.tty.limit_bytes={CAP}'.encode(),r.stdout)
                    self.assertNotIn(b'lv2.exit_status=',r.stdout)
                else:
                    self.assertIn(b'stop=guest-exit ',r.stdout);self.assertIn(b'lv2.exit_status=0',r.stdout)
    def test_legacy_and_opt_in_different(self):
        r=self.invoke(old_image('cap'),'--lv2');self.assertEqual(r.returncode,1);self.assertIn(b'lv2.tty.limit_bytes=16384',r.stdout)
        r=self.invoke(old_image('cap'),'--lv2-tty-large');self.assertEqual(r.returncode,0,r.stdout);self.assertIn(b'bytes=16385',r.stdout);self.assertIn(b'lv2.exit_status=0',r.stdout)
        r=self.invoke(image('cap'),'--lv2');self.assertEqual(r.returncode,1,r.stdout);self.assertIn(b'lv2.tty.limit_bytes=16384',r.stdout);self.assertNotIn(b'lv2.tty.channel=',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve());unittest.main()
