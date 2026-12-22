import sys
import tempfile
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from trace_public_basic import CHECKS,STAGES,check_file,hook_fields,stdout_fields

class TraceTests(unittest.TestCase):
    def test_strict_cli_record(self):
        rows=['prx.imports=12 supported=3','stop=unhandled-syscall pc=0x172d8 opcode=0x44000002 retired=124',
              'prx.calls=2','ppu.main_tls_initialized=1','lv2.unhandled_id=352']
        self.assertEqual(stdout_fields('\n'.join(rows)),(12,3,'unhandled-syscall',0x172d8,0x44000002,124,2,1,
                                                      {'lv2.unhandled_id':'352'}))
        for bad in [rows[:-3],rows+['stop=invalid'],rows+[rows[-1]],rows+['mixed human output'],
                    rows[:3]+['ppu.main_tls_initialized=2']]:
            with self.assertRaises(ValueError):stdout_fields('\n'.join(bad))
    def test_hook_transitions(self):
        for stage in ('exit-hooks','extsw'):
            self.assertEqual(hook_fields(stage,2633),{})
            self.assertEqual(hook_fields(stage,2634),{'prx.atexitspawn.descriptor':'0x20080'})
            self.assertEqual(hook_fields(stage,2646),hook_fields(stage,2634))
            self.assertEqual(hook_fields(stage,2647),{
                'prx.atexitspawn.descriptor':'0x20080','prx.at_Exitspawn.descriptor':'0x20078'})
        self.assertEqual(hook_fields('extsh',2634),{})
    def test_hash_gate(self):
        with tempfile.TemporaryDirectory() as td:
            f=Path(td)/'basic.ppu.elf';f.write_bytes(b'\x7fELF'+bytes(89096))
            with self.assertRaises(ValueError):check_file(f)
    def test_tail_bounds_and_sequence(self):
        cs=[c[0] for c in CHECKS];self.assertEqual(cs,sorted(set(cs)))
        for last,_,_,_,_,retired,_,_ in STAGES.values():
            self.assertIn(last,cs);self.assertLessEqual(last,retired);self.assertLessEqual(retired,last+1)
if __name__=='__main__':unittest.main()
