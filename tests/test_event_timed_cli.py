#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_event_timed_fixture import image
EXE=Path(sys.argv.pop(1)).resolve()
class Test(unittest.TestCase):
    def run_case(self,mode,code,required,extra=()):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'own.elf';raw=image(mode);p.write_bytes(raw)
            r=subprocess.run([EXE,'--lv2-event-flags-timed',p,*extra],cwd=d,capture_output=True,text=True,timeout=15)
            self.assertEqual(r.returncode,code);self.assertEqual(r.stderr,'')
            for line in required:self.assertIn(line,r.stdout.splitlines())
            self.assertNotIn('lv2.unhandled_id=',r.stdout)
            self.assertEqual(os.listdir(d),['own.elf']);self.assertEqual(p.read_bytes(),raw)
    def test_timed(self):
        self.run_case('timed',0,['stop=guest-exit pc=0x10b4 opcode=0x44000002 retired=45','lv2.event_timed waits=1 timeouts=1','lv2.virtual_us=1','lv2.exit_status=0'])
    def test_budget_boundary(self):
        self.run_case('timed',1,['stop=timer-wait pc=0x103c opcode=0x44000002 retired=16','lv2.event_timed waits=1 timeouts=0','lv2.wait_until_us=1'],('16',))
    def test_infinite(self):
        self.run_case('infinite',1,['stop=model-limit pc=0x103c opcode=0x44000002 retired=16','lv2.event_timed waits=0 timeouts=0','lv2.event_flag id=0x98000001 pattern=0x5 protocol=2 type=131072'])
if __name__=='__main__':unittest.main()
