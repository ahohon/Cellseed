import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from check_historical_basic import ELF,EXPECTED,escaped,evaluate,pinned

OK='stop=guest-exit pc=0x1870c opcode=0x44000002 retired=10000\n'
FAIL='stop=unhandled-syscall pc=0x10af0 opcode=0x44000002 retired=9000\n'
TLS='ppu.main_tls_initialized=1\n'
STATUS='lv2.exit_status=0\n'
# For observer-unit testing only: intentionally NOT the historical output.
REF=b'a\n"\0\\\xff\t\r'
def output(ch=0,data=REF):
    return f'lv2.tty.channel={ch} bytes={len(data)} text="{escaped(data)}"\n'

class Oracle(unittest.TestCase):
    def test_exact_bytes_exit_and_tls(self):
        r=evaluate(OK+output()+TLS+STATUS,0,REF);self.assertTrue(r['complete']);self.assertEqual(r['stdout_bytes'],len(REF))
        for text,rc in [(OK+output()+TLS+STATUS,1),(OK+output()+TLS+'lv2.exit_status=-1\n',1),
                        (OK+output()+'ppu.main_tls_initialized=0\n'+STATUS,0),
                        (OK+output()+TLS+STATUS+'prx.unhandled=sysPrxForUser:0x0\n',0)]:
            self.assertFalse(evaluate(text,rc,REF)['complete'])
    def test_output_is_not_completion(self):
        r=evaluate(FAIL+output()+TLS+'lv2.unhandled_id=988\n',1,REF);self.assertTrue(r['stdout_exact']);self.assertFalse(r['clean_exit'])
        self.assertFalse(r['complete']);self.assertIsNone(r['guest_exit_status']);self.assertEqual(r['pc'],'0x10af0')
    def test_wrong_route_or_extra_data(self):
        for lines in [output(1),output(0,REF[:-1]),output(0,REF+b'x'),'']:
            self.assertFalse(evaluate(OK+lines+TLS+STATUS,0,REF)['stdout_exact'])
        r=evaluate(OK+output()+output(1,b'err')+TLS+STATUS,0,REF);self.assertTrue(r['stdout_exact']);self.assertFalse(r['complete'])
        self.assertEqual(r['other_tty_bytes'],3)
        r=evaluate(OK+'lv2.tty.channel=0 bytes=257 text="x" omitted=1\n'+TLS+STATUS,0,REF)
        self.assertFalse(r['complete'])
    def test_reject_inconsistent_reports(self):
        for lines in [OK+TLS,FAIL+TLS+STATUS,OK+output()+output()+TLS+STATUS,OK+'lv2.tty.channel=16 bytes=1 text="X"\n'+TLS+STATUS,
                      OK+'lv2.tty.channel=0 bytes=700 text="X"\n'+TLS+STATUS,'',OK+OK+TLS+STATUS,OK+TLS+TLS+STATUS]:
            with self.assertRaises(ValueError):evaluate(lines,0,REF)
    def test_pin_rejects_replaced_inputs(self):
        with tempfile.TemporaryDirectory() as work:
            for n,digest in [ELF,EXPECTED]:
                fn=Path(work)/'wrong';fn.write_bytes(bytes(n))
                with self.assertRaises(ValueError):pinned(fn,(n,digest))
                fn.write_bytes(bytes(n+1))
                with self.assertRaises(ValueError):pinned(fn,(n,digest))
if __name__=='__main__':unittest.main()
