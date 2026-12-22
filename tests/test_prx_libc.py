from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

TOOLS=Path(__file__).resolve().parents[1]/"tools"
sys.path.insert(0,str(TOOLS))
from make_libc_import_fixture import image
from psl1ght_imports import inventory


class LibcCliTests(unittest.TestCase):
    def execute(self, data):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"own.elf";path.write_bytes(data)
            r=subprocess.run([BIN,"--lv2-imports",str(path)],text=True,capture_output=True,timeout=10)
            self.assertEqual(path.read_bytes(),data)
            return r

    def test_guest_calls_and_checks_high_heap(self):
        data=image()
        report=inventory(data)
        self.assertEqual(report["runtime_candidates"],3)
        self.assertEqual(report["runtime_unsupported"],1)
        self.assertEqual(sorted(it["symbol"] for it in report["libraries"][0]["imports"]),
                         ["sysMemcpy","sysMemmove","sysStrlen"])
        result=self.execute(data)
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertEqual(result.stdout.splitlines(),["prx.imports=4 supported=3",
            "stop=guest-exit pc=0x1814c opcode=0x44000002 retired=219","prx.calls=8","lv2.exit_status=0"])

    def test_negative_guest_calls(self):
        for kind, stop in (("overlap","model-limit"),("no-nul","memory-fault"),
                           ("stale","memory-fault"),("unknown","unhandled-import")):
            with self.subTest(kind=kind):
                r=self.execute(image(kind))
                self.assertEqual(r.returncode,1)
                self.assertIn("stop="+stop,r.stdout)
                self.assertIn("prx.calls=9",r.stdout)
                if kind!="unknown":
                    nid={"overlap":"0x6bf66ea7","no-nul":"0x2d36462b","stale":"0x6bf66ea7"}[kind]
                    self.assertIn("prx.fault=sysPrxForUser:"+nid,r.stdout)
                self.assertNotIn("exit_status=",r.stdout)

    def test_same_nid_wrong_module_is_not_a_libc_function(self):
        data=bytearray(image("unknown")); struct.pack_into(">I",data,0x1dc,0x6bf66ea7)
        r=self.execute(data)
        self.assertEqual(r.returncode,1)
        self.assertIn("prx.unhandled=cellGcmSys:0x6bf66ea7",r.stdout)


if __name__=="__main__":
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
