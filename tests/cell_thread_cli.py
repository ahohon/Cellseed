"""Independent CLI boundaries for compact CELL_LV2 startup and main-thread TLS."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
TOOLS=Path(__file__).resolve().parents[1]/'tools'
sys.path.insert(0,str(TOOLS))
from make_cell_thread_fixture import image,PH,TLS_PH

class ThreadTests(unittest.TestCase):
    def run_elf(self, data, *args, mode='--lv2-cell-thread'):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'input.elf'; path.write_bytes(data)
            result=subprocess.run([BIN,mode,path,*args],capture_output=True,text=True,timeout=10)
            self.assertEqual(path.read_bytes(),data)
            return result
    def test_guest_tls(self):
        for name in ('normal','zero-only'):
            r=self.run_elf(image(name));self.assertEqual(r.returncode,0,r.stderr)
            self.assertEqual(r.stdout.splitlines(),['prx.imports=3 supported=1',
                'stop=guest-exit pc=0x180bc opcode=0x44000002 retired=64',
                'prx.calls=1','ppu.main_tls_initialized=1','lv2.exit_status=0'])
    def test_call_budget(self):
        data=image()
        for n in range(1,65):
            r=self.run_elf(data,str(n));self.assertIn(f'retired={n}\n',r.stdout)
            if n==64:self.assertEqual(r.returncode,0)
            else:self.assertEqual(r.returncode,1);self.assertIn('stop=budget',r.stdout)
            after='prx.calls=1' in r.stdout
            self.assertIn(f'ppu.main_tls_initialized={int(after)}',r.stdout)
    def test_bad_args_and_repeated_call_are_not_success(self):
        for case,count,ready in [('bad-args',1,0),('repeat',2,1)]:
            r=self.run_elf(image(case));self.assertEqual(r.returncode,1);self.assertIn('stop=model-limit',r.stdout)
            self.assertIn(f'prx.calls={count}',r.stdout.splitlines());self.assertIn(f'ppu.main_tls_initialized={ready}',r.stdout.splitlines())
            self.assertIn('prx.fault=sysPrxForUser:0x744680a2',r.stdout.splitlines())
            self.assertNotIn('lv2.exit_status=',r.stdout)
    def test_other_module_is_unhandled(self):
        data=bytearray(image());data[0x1c0:0x1c6]=b'other\0';r=self.run_elf(data)
        self.assertIn('prx.unhandled=other:0x744680a2',r.stdout);self.assertIn('ppu.main_tls_initialized=0',r.stdout)
        self.assertNotEqual(r.returncode,0)
    def test_template_and_entry_validation(self):
        for off,fmt,val in [(7,'B',0),(8,'B',3),(24,'Q',0x23011),(24,'Q',0x23040),
                            (0x310,'I',0x23020),(0x310,'I',0x18001),(0x314,'I',0),
                            (TLS_PH+4,'I',6),(TLS_PH+8,'Q',0x330),(TLS_PH+16,'Q',0x23009),
                            (TLS_PH+32,'Q',24),(TLS_PH+40,'Q',0),(TLS_PH+40,'Q',65536),
                            (TLS_PH+48,'Q',3),(TLS_PH+48,'Q',8192),(TLS_PH+8,'Q',0xfffffff0),
                            (TLS_PH+16,'Q',0x80000000),(TLS_PH,'I',0),(PH+56+32,'Q',0x20)]:
            with self.subTest(off=off,fmt=fmt,val=val):
                data=bytearray(image());struct.pack_into('>'+fmt,data,off,val);r=self.run_elf(data)
                self.assertEqual(r.returncode,1);self.assertEqual(r.stdout,'');self.assertTrue(r.stderr)
    def test_duplicate_and_overlap(self):
        for row in [(7,4,0x320,0x23020,0x23020,4,12,16),(1,6,0,0x1fd0000,0x1fd0000,0,4,16)]:
            data=bytearray(image());struct.pack_into('>H',data,56,6);struct.pack_into('>IIQQQQQQ',data,PH+56*5,*row)
            r=self.run_elf(data);self.assertEqual(r.returncode,1);self.assertEqual(r.stdout,'')
    def test_old_modes_still_reject_tls(self):
        for mode in ('--elf','--elf-v1','--lv2','--lv2-v1','--lv2-imports','--lv2-imports-v1'):
            r=self.run_elf(image(),mode=mode);self.assertEqual(r.returncode,1);self.assertEqual(r.stdout,'')
            self.assertIn('PT_TLS thread-local storage is not supported',r.stderr)

if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve());unittest.main()
