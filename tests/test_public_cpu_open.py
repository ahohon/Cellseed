import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from verify_public_cpu_open import CASES,identify,verify

class PublicOpenTests(unittest.TestCase):
    def setUp(self):
        self.row=CASES['ppu_integer_compare']
    def lines(self,budget):
        _,_,pc,at=self.row
        tail=[f'prx.calls=18','ppu.main_tls_initialized=1']
        if budget<at:return [f'stop=budget pc={pc:#x} opcode=0x00000000 retired={budget}',*tail]
        return [f'stop=unhandled-syscall pc={pc:#x} opcode=0x44000002 retired={at}',*tail,'lv2.unhandled_id=801']
    def test_exact(self):
        r=verify('unit',self.row,self.lines)
        self.assertEqual([x['retired'] for x in r['observations']],[3628,3629,3629])
    def test_mismatch(self):
        for before in ('lv2.unhandled_id=801','prx.calls=18','opcode=0x44000002','retired=3629'):
            with self.subTest(before=before),self.assertRaises(ValueError):
                verify('unit',self.row,lambda n: [s.replace(before,'BROKEN') for s in self.lines(n)])
    def test_fabricated_output(self):
        for line in ('lv2.tty.channel=0 bytes=1 text="X"','prx.unhandled=x:0x1234',
                     'lv2.exit_status=0','prx.calls=18'):
            with self.subTest(line=line),self.assertRaises(ValueError):
                verify('unit',self.row,lambda n: self.lines(n)+[line])
    def test_unpinned(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'not-published.elf'
            p.write_bytes(b'bad')
            with self.assertRaisesRegex(ValueError,'pinned original size'):identify(p)
            p.write_bytes(b'\x7fELF\x02\x02'+bytes(self.row[0]-6))
            with self.assertRaisesRegex(ValueError,'SHA-256'):identify(p)
if __name__=='__main__':unittest.main()
