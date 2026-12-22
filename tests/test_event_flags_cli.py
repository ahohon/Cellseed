from pathlib import Path
import subprocess,sys,tempfile,unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_event_flags_fixture import image
class EventFlagsCli(unittest.TestCase):
    def runelf(self,fixture,profile='--lv2-event-flags'):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'own.elf';data=image(fixture);path.write_bytes(data)
            r=subprocess.run([BIN,profile,str(path)],cwd=d,capture_output=True,text=True,timeout=10)
            self.assertEqual(list(Path(d).iterdir()),[path]);self.assertEqual(path.read_bytes(),data);self.assertFalse(r.stderr);return r
    def test_normal_lifecycle_and_create_errors(self):
        r=self.runelf('normal');self.assertEqual(r.returncode,0,r.stdout);self.assertIn('lv2.exit_status=0',r.stdout);self.assertIn('lv2.event_flags creates=1 destroys=1 gets=3 sets=1 clears=1 reaped=0 live=0',r.stdout)
        r=self.runelf('bad-create');self.assertEqual(r.returncode,0,r.stdout);self.assertIn('lv2.event_flags creates=0 destroys=0 gets=0 sets=0 clears=0 reaped=0 live=0',r.stdout)
    def test_no_fake_wait_or_shared_objects(self):
        r=self.runelf('wait');self.assertEqual(r.returncode,1,r.stdout);self.assertIn('lv2.unhandled_id=85',r.stdout);self.assertIn('creates=1 destroys=0 gets=0 sets=0 clears=0 reaped=0 live=1',r.stdout);self.assertIn('pattern=0x5',r.stdout);self.assertNotIn('lv2.exit_status=',r.stdout)
        r=self.runelf('shared');self.assertEqual(r.returncode,1,r.stdout);self.assertIn('stop=model-limit ',r.stdout);self.assertIn('creates=0 destroys=0 gets=0 sets=0 clears=0 reaped=0 live=0',r.stdout)
        r=self.runelf('normal','--lv2');self.assertEqual(r.returncode,1,r.stdout);self.assertIn('lv2.unhandled_id=82',r.stdout);self.assertNotIn('lv2.event_flags',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve());unittest.main()
