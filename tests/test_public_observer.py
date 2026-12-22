import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from inspect_public_basic import STDOUT_REQUIREMENT,certify,escaped,parse

class ObserverNegativeTests(unittest.TestCase):
    def test_guest_string_is_not_output_and_stop_is_not_exit(self):
        r={'terminal':{'stop':'unsupported-instruction','exit_status':None},'tty_bytes_by_channel':{},
           'events':[{'event':'puts','argument_hex':'616263'}]}
        with self.assertRaises(ValueError):certify(r,tty='0:616263')
        with self.assertRaises(ValueError):certify(r,exit_status=0)
        r['tty_bytes_by_channel']['1']='616263'
        certify(r,tty='1:616263')
        with self.assertRaises(ValueError):certify(r,tty='0:616263')
        r['tty_bytes_by_channel']['0']='616263';certify(r,tty='0:616263')
        with self.assertRaises(ValueError):certify(r,tty='2:616263')
        r['terminal']={'stop':'guest-exit','exit_status':7};certify(r,exit_status=7)
    def test_historical_fd1_is_channel_zero_not_stderr(self):
        val='48656c6c6f20576f726c64210a'
        report={'tty_bytes_by_channel':{'1':val},'terminal':{}}
        with self.assertRaises(ValueError):certify(report,tty=STDOUT_REQUIREMENT)
        report['tty_bytes_by_channel']['0']=val[:-2]
        with self.assertRaises(ValueError):certify(report,tty=STDOUT_REQUIREMENT)
        report['tty_bytes_by_channel']['0']=val;certify(report,tty=STDOUT_REQUIREMENT)
    def test_parse_exact_bytes_and_no_guest_exit(self):
        data='main 100 65536\nterminal 172 budget 65540 0 0 0 0 0 none\ntty 1 0\ntty 4 255\n'
        e,t,m=parse(data);self.assertEqual(m,[(1,0),(4,255)])
        self.assertIsNone(t['exit_status']);self.assertEqual(e[0]['event'],'main')
        with self.assertRaises(ValueError):parse(data+'terminal 172 budget 65540 0 0 0 0 0 none\n')
        self.assertEqual(escaped(bytes((0,10,9,13,34,92,255))),r'\x00\n\t\r\"\\\xff')
if __name__=='__main__':unittest.main()
