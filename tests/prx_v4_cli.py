"""PRX v4 runtime and inventory boundaries. Only original, built-in guests."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_cell_thread_fixture import v4_image, PH
from psl1ght_imports import inventory, InventoryError

PARAM=PH+2*56

class V4Tests(unittest.TestCase):
    def invoke(self,data):
        with tempfile.TemporaryDirectory() as d:
            f=Path(d)/'own.elf'; f.write_bytes(data)
            r=subprocess.run([BIN,'--lv2-cell-thread',f],capture_output=True,text=True,timeout=10)
            self.assertEqual(f.read_bytes(),data)
            return r
    def changed(self,*changes):
        d=bytearray(v4_image())
        for off,fmt,*values in changes:struct.pack_into('>'+fmt,d,off,*values)
        return d
    def test_guest_calls_and_checks_tls(self):
        data=v4_image(); r=self.invoke(data)
        self.assertEqual((r.returncode,r.stderr,r.stdout.splitlines()),(0,'',[
            'prx.imports=3 supported=1','stop=guest-exit pc=0x180bc opcode=0x44000002 retired=64',
            'prx.calls=1','ppu.main_tls_initialized=1','lv2.exit_status=0']))
        report=inventory(data);self.assertEqual(report['function_imports'],3)
        self.assertEqual(report['runtime_candidates'],1);self.assertFalse(report['executed'])
    def test_unknown_nids_are_traps_not_success(self):
        for case in ('nid','module'):
            with self.subTest(case=case):
                d=self.changed((0x1d8,'I',0x12345678)) if case=='nid' else bytearray(v4_image())
                if case=='module':d[0x1c0:0x1c6]=b'other\0'
                r=self.invoke(d);self.assertEqual(r.returncode,1)
                self.assertIn('stop=unhandled-import',r.stdout);self.assertIn('prx.calls=1',r.stdout)
                self.assertIn('sysPrxForUser:0x12345678' if case=='nid' else 'other:0x744680a2',r.stdout)
                self.assertNotIn('lv2.exit_status=',r.stdout)
    def test_format_and_metadata_fail_before_guest(self):
        changes=[
            [(0x200,'I',40)],[(0x204,'I',0)],[(0x208,'I',2)],[(0x208,'I',5)],
            [(0x210,'II',0,0)],[(0x210,'II',3,3)],[(0x210,'II',0x22000,0x22000)],
            [(0x210,'I',0x1013c)],[(0x210,'I',0x10144)],
            [(0x220,'I',0x01000000)],*([ (0x200+i,'B',1) ] for i in range(36,64)),
            [(PH+32,'QQ',0x23f,0x240)],[(PH+4,'I',7)],[(PH+56+4,'I',7)],
            [(PARAM+4,'I',4)],[(PARAM+48,'Q',8)],[(PARAM+8,'Q',0x204)],
            [(PARAM+16,'Q',0x10201)],[(PARAM+32,'QQ',60,64)],[(PARAM+32,'QQ',64,68)],
            [(0x140+8,'I',1)],[(0x16c,'I',0x1c000001)],[(0x16c+24,'I',0x23000)],
            [(0x140+20,'I',0x10238)],[(0x16c+24,'I',0x23fff)]
        ]
        for c in changes:
            with self.subTest(changes=c):
                d=self.changed(*c);r=self.invoke(d);self.assertEqual((r.returncode,r.stdout),(1,''))
                self.assertIn('imports:',r.stderr)
        for j in [0x208,0x210,0x220,0x224,0x228,0x22c,0x23f]:
            with self.assertRaises(InventoryError):inventory(bytes(self.changed((j,'B',0xff))))
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve());unittest.main()
