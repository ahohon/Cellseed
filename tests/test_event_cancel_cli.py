#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_event_cancel_fixture import image
EXE=Path(sys.argv.pop(1)).resolve()
class Test(unittest.TestCase):
    def run_case(self,profile,code,required,forbidden):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'own.elf';raw=image();p.write_bytes(raw)
            r=subprocess.run([EXE,profile,p],cwd=d,capture_output=True,text=True,timeout=15)
            self.assertEqual(r.returncode,code);self.assertEqual(r.stderr,'')
            for line in required:self.assertIn(line,r.stdout.splitlines())
            for line in forbidden:self.assertNotIn(line,r.stdout)
            self.assertEqual(os.listdir(d),['own.elf']);self.assertEqual(p.read_bytes(),raw)
    def test_cancel(self):
        self.run_case('--lv2-event-flags-cancel',0,['stop=guest-exit pc=0x10f0 opcode=0x44000002 retired=60','lv2.event_cancel calls=2 woken=0','lv2.exit_status=0'],['lv2.unhandled_id='])
    def test_legacy(self):
        self.run_case('--lv2-event-flags-timed',1,['stop=unhandled-syscall pc=0x1030 opcode=0x44000002 retired=13','lv2.unhandled_id=132','lv2.event_flag id=0x98000001 pattern=0x5 protocol=2 type=131072'],['lv2.event_cancel','lv2.exit_status='])
if __name__=='__main__':unittest.main()
