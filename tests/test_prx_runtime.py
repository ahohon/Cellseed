from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

TOOLS=Path(__file__).resolve().parents[1]/"tools"
sys.path.insert(0,str(TOOLS))
from make_runtime_import_fixture import image
from psl1ght_imports import inventory


class RuntimeTests(unittest.TestCase):
    def run_elf(self, data, *args, mode="--lv2-imports"):
        with tempfile.TemporaryDirectory() as tmp:
            f=Path(tmp)/"input.elf"
            f.write_bytes(data)
            r=subprocess.run([BIN,mode,str(f),*args],capture_output=True,text=True,timeout=10)
            self.assertEqual(f.read_bytes(),data)
            return r

    def test_return_and_full_width_result(self):
        data=image()
        self.assertEqual(inventory(data)["function_imports"],3)
        r=self.run_elf(data)
        self.assertEqual(r.returncode,0,r.stderr)
        self.assertEqual(r.stdout.splitlines(),["prx.imports=3 supported=1",
            "stop=guest-exit pc=0x18084 opcode=0x44000002 retired=67",
            "prx.calls=2","lv2.virtual_us=5000000023","lv2.exit_status=0"])

    def test_elfv1_descriptor_entry_and_import_descriptor_are_distinct(self):
        d=image(descriptor=True)
        self.assertEqual(inventory(d)["function_imports"],3)
        r=self.run_elf(d,mode="--lv2-imports-v1")
        self.assertEqual(r.returncode,0,r.stderr)
        self.assertIn("prx.calls=2",r.stdout)
        self.assertIn("retired=67",r.stdout)

    def test_unknown_called_via_real_guest_stub_is_not_success(self):
        r=self.run_elf(image(True))
        self.assertEqual(r.returncode,1)
        self.assertIn("stop=unhandled-import",r.stdout)
        self.assertIn("prx.unhandled=cellGcmSys:0xdc09357e",r.stdout)
        self.assertIn("prx.calls=2",r.stdout)
        self.assertNotIn("exit_status=",r.stdout)

    def test_unknown_with_identical_nid_and_wrong_module_is_not_time(self):
        d=bytearray(image(True)); struct.pack_into(">I",d,0x1d0,0x8461e528)
        r=self.run_elf(d)
        self.assertIn("prx.unhandled=cellGcmSys:0x8461e528",r.stdout)
        self.assertEqual(r.returncode,1)

    def test_budget_counts_guest_branches_and_trampoline(self):
        d=image()
        self.assertEqual(self.run_elf(d,"66").returncode,1)
        self.assertIn("stop=budget",self.run_elf(d,"66").stdout)
        self.assertEqual(self.run_elf(d,"67").returncode,0)

    def test_bad_metadata_fails_before_first_instruction(self):
        for off,fmt,val in ((0x16c+20,"I",0xffffffff),(0x140+8,"I",1),(0x140+24,"I",0x101d0),
                            (0x16c+24,"I",0x23000),(0x16c+6,"H",4096),(0x300,"I",0x32000),
                            (0x140+16,"I",0x23fff),(0x200+28,"I",0x1019c),(7,"B",0)):
            with self.subTest(off=off,val=val):
                d=bytearray(image());struct.pack_into(">"+fmt,d,off,val)
                r=self.run_elf(d)
                self.assertEqual(r.returncode,1);self.assertEqual(r.stdout,"")
                self.assertIn("imports:",r.stderr)

    def test_scratch_collision_rejected_before_patch(self):
        d=bytearray(image())
        struct.pack_into(">H",d,56,5)
        struct.pack_into(">IIQQQQQQ",d,64+4*56,1,6,0,0x1ff0000,0x1ff0000,0,64,1)
        r=self.run_elf(d)
        self.assertEqual(r.returncode,1)
        self.assertEqual(r.stdout,"")
        self.assertIn("reserved import arena",r.stderr)

    def test_runtime_is_not_enabled_by_raw_lv2(self):
        r=self.run_elf(image(),"200",mode="--lv2")
        self.assertEqual(r.returncode,1)
        self.assertNotIn("prx.",r.stdout)
        self.assertNotIn("lv2.exit_status=0",r.stdout)


if __name__=="__main__":
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
