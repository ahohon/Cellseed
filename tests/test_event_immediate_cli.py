#!/usr/bin/env python3
import os
import sys, subprocess, tempfile, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_event_immediate_fixture import image
EXE=Path(sys.argv.pop(1)).resolve()
class Test(unittest.TestCase):
    def run_case(self,mode,code,required):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'own.elf';raw=image(mode);p.write_bytes(raw)
            r=subprocess.run([EXE,'--lv2-event-flags-immediate',p],cwd=d,capture_output=True,text=True,timeout=15)
            self.assertEqual(r.returncode,code);self.assertEqual(r.stderr,'')
            for line in required:self.assertIn(line,r.stdout.splitlines())
            self.assertNotIn('lv2.unhandled_id=',r.stdout)
            self.assertEqual(os.listdir(d),['own.elf']);self.assertEqual(p.read_bytes(),raw)
    def test_immediate(self):
        self.run_case('immediate',0,['stop=guest-exit pc=0x1190 opcode=0x44000002 retired=100','lv2.event_immediate waits=2 trywaits=1 busy=1','lv2.exit_status=0'])
    def test_blocked(self):
        self.run_case('blocked',1,['stop=model-limit pc=0x103c opcode=0x44000002 retired=16','lv2.event_immediate waits=0 trywaits=0 busy=0','lv2.event_flag id=0x98000001 pattern=0x5 protocol=2 type=131072'])
if __name__=='__main__':unittest.main()
