from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_ram_output_fixture import image,PAYLOAD,RAMFS_CAPACITY
class RamOutputCli(unittest.TestCase):
    def runelf(self,mode,cmd='--lv2-ramfs',budget=None):
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';files=image(mode);fn.write_bytes(files)
            p=subprocess.run([BIN,cmd,str(fn)]+([] if budget is None else [str(budget)]),
                             capture_output=True,text=True,timeout=10,cwd=d)
            # Compare actual entry names, not reconstructed full paths:
            # MSYS2 Windows pathlib may use different separators for iterdir.
            self.assertEqual(os.listdir(d), ['own.elf']);self.assertEqual(fn.read_bytes(),files)
            self.assertNotIn('lv2.tty.channel=',p.stdout);return p
    def test_directory_entry_names_detect_unexpected_files(self):
        # The isolation invariant is an exact single entry (including
        # on Windows); neither paths nor their separator spellings matter.
        with tempfile.TemporaryDirectory() as d:
            fn=Path(d)/'own.elf';fn.write_bytes(b'fixture')
            self.assertEqual(os.listdir(d), ['own.elf'])
            (Path(d)/'unexpected').mkdir()
            self.assertNotEqual(os.listdir(d), ['own.elf'])
            (Path(d)/'unexpected').rmdir()
            (Path(d)/'output.txt').write_bytes(b'output')
            self.assertNotEqual(os.listdir(d), ['own.elf'])
            self.assertEqual(fn.read_bytes(), b'fixture')
    def test_guest_binary_output_separate_from_stdout(self):
        for mode,closes in [('ok',1),('close-by-exit',0),('stale',1)]:
            p=self.runelf(mode);self.assertEqual(p.returncode,0,p.stdout+p.stderr)
            self.assertIn(f'exists=1 open=0 bytes=9 opens=1 writes=2 closes={closes}',p.stdout)
            self.assertIn('lv2.ramfs.data_hex='+(PAYLOAD+PAYLOAD[2:4]).hex()+'\n',p.stdout)
            self.assertIn('lv2.exit_status=0',p.stdout)
    def test_no_default_or_open_on_rejected_input(self):
        p=self.runelf('ok','--lv2');self.assertEqual(p.returncode,1);self.assertIn('lv2.unhandled_id=801',p.stdout)
        self.assertNotIn('lv2.ramfs.',p.stdout)
        for mode in ('bad-path','bad-flags','bad-arg','bad-output'):
            p=self.runelf(mode);self.assertEqual(p.returncode,0 if mode=='bad-output' else 1,p.stdout)
            self.assertIn('exists=0 open=0 bytes=0 opens=0 writes=0 closes=0',p.stdout);self.assertNotIn('data_hex=',p.stdout)
    def test_fd_and_cap_errors_do_not_commit_content(self):
        for mode,rc in [('double-open',1),('over-limit',1),('bad-fd',0)]:
            p=self.runelf(mode);self.assertEqual(p.returncode,rc,p.stdout)
            self.assertIn('bytes=0 opens=1 writes=0',p.stdout);self.assertIn('lv2.ramfs.data_hex=\n',p.stdout)
        for mode,size,rc in [('legacy-cap',256*1024,0),('cap',RAMFS_CAPACITY,0),('cap-over-one',RAMFS_CAPACITY,1)]:
            with self.subTest(mode=mode):
                p=self.runelf(mode);self.assertEqual(p.returncode,rc,p.stdout[:400]+p.stderr[:400])
                line=next(l for l in p.stdout.splitlines() if l.startswith('lv2.ramfs.data_hex='))
                raw=bytes.fromhex(line.split('=',1)[1]);self.assertEqual(len(raw),size)
                self.assertEqual(raw[:len(PAYLOAD)],PAYLOAD);self.assertFalse(any(raw[len(PAYLOAD):]))
                self.assertIn(f'exists=1 open={rc} bytes={size} opens=1 writes=2 closes={1-rc}',p.stdout)
                if rc:
                    self.assertIn('stop=model-limit',p.stdout)
                    self.assertNotIn('lv2.exit_status=',p.stdout)
                else:
                    self.assertIn('lv2.exit_status=0',p.stdout)
    def test_budget_is_not_exit(self):
        p=self.runelf('ok',budget=1);self.assertEqual(p.returncode,1);self.assertIn('stop=budget',p.stdout)
        self.assertNotIn('lv2.exit_status=',p.stdout);self.assertIn('exists=0',p.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
