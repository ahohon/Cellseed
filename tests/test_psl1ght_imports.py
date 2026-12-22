import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

TOOLS=Path(__file__).resolve().parents[1]/"tools"
sys.path.insert(0,str(TOOLS))
from make_import_fixture import image
from psl1ght_imports import inventory, InventoryError, inspect_file, MAX_FILE


def patch(off,fmt,*args):
    b=bytearray(image())
    struct.pack_into(">"+fmt,b,off,*args)
    return bytes(b)


class ImportTests(unittest.TestCase):
    def bad(self,data):
        with self.assertRaises(InventoryError):
            inventory(data)

    def test_roundtrip(self):
        r=inventory(image())
        self.assertEqual((r["function_imports"],r["resolved_names"],r["unknown_names"],
                          r["runtime_candidates"],r["runtime_bound"],r["runtime_unsupported"],r["executed"]),(3,2,1,1,0,2,False))
        a,b=r["libraries"]
        self.assertEqual([x["symbol"] for x in a["imports"]],["gcmSetFlip",None])
        self.assertEqual(b["imports"][0]["symbol"],"sysGetSystemTime")
        self.assertEqual(b["imports"][0]["slot_va"],"0x00023008")

    def test_key_uses_module_and_nid(self):
        r=inventory(patch(0x1d8,"I",0xdc09357e)) # exists, but in a different module
        self.assertEqual(r["resolved_names"],1)
        self.assertEqual(r["libraries"][1]["imports"][0]["name_status"],"unknown")

    def test_not_elf_or_not_finalized(self):
        for off,fmt,val in ((0,"I",0),(4,"B",1),(5,"B",1),(7,"B",0),(16,"H",3),(18,"H",23)):
            with self.subTest(off=off): self.bad(patch(off,fmt,val))

    def test_all_truncations_reject_without_struct_exception(self):
        d=image()
        for limit in range(len(d)):
            self.bad(d[:limit])

    def test_header_bounds_and_counts(self):
        for off,fmt,v in ((32,"Q",2**64-1),(40,"Q",2**64-1),(56,"H",65535),
                          (60,"H",65535),(62,"H",8),(64+16,"Q",2**32-1)):
            with self.subTest(off=off): self.bad(patch(off,fmt,v))

    def test_mapped_bytes_required_for_slot_and_record(self):
        for off,fmt,v in ((64+56+32,"Q",8),(64+56+4,"I",4),(0x500+2*64+24,"Q",0x144),
                          (0x500+2*64+4,"I",8),(64+56+16,"Q",0x10000),
                          (0x500+2*64+32,"Q",87)):
            with self.subTest(off=off): self.bad(patch(off,fmt,v))

    def test_library_name_must_be_contained_safe_ascii(self):
        for data in (patch(0x140+16,"I",0xffffffff),patch(0x1b0,"B",1),
                     patch(0x140+16,"I",0x101cd),patch(0x1cd,"B",65),
                     patch(0x16c+16,"I",0x101b0)):
            self.bad(data)

    def test_arrays_must_be_complete_with_disjoint_records(self):
        for off,fmt,v in ((0x140+6,"H",0),(0x140+6,"H",65535),(0x16c+6,"H",2),
                          (0x16c+20,"I",0x101d4),(0x16c+24,"I",0x23004),
                          (0x16c+20,"I",0x101d9),(0x16c+24,"I",0xfffffffc)):
            with self.subTest(off=off,v=v): self.bad(patch(off,fmt,v))

    def test_header_variants_and_prx_bounds_rejected(self):
        for off,fmt,v in ((0x140,"I",0x1c000001),(0x140+4,"H",0x1234),(0x140+28,"I",1),
                          (0x200+4,"I",0),(0x200+28,"I",0x1019c),(64+2*56+32,"Q",32)):
            with self.subTest(off=off): self.bad(patch(off,fmt,v))

    def test_shstr_boundaries_and_duplicate_metadata(self):
        for off, fmt, v in ((0x500+2*64,"I",0xffffffff),(0x500+7*64+32,"Q",2),
                            (0x500+5*64,"I",7),(0x500+2*64+16,"Q",0x101b0)):
            with self.subTest(off=off): self.bad(patch(off,fmt,v))

    def test_cli_codes_and_input_is_never_modified(self):
        with tempfile.TemporaryDirectory() as tmp:
            f=Path(tmp)/"test.elf"
            subprocess.run([sys.executable,str(TOOLS/"make_import_fixture.py"),str(f)],check=True)
            data=f.read_bytes()
            for strict in (False,True):
                args=[sys.executable,str(TOOLS/"psl1ght_imports.py"),str(f)]
                if strict: args.append("--require-bound")
                r=subprocess.run(args,text=True,capture_output=True,timeout=5)
                self.assertEqual(r.returncode,3 if strict else 0,r.stderr)
                self.assertEqual(json.loads(r.stdout),inventory(data))
                self.assertEqual(f.read_bytes(),data)
            f.write_bytes(data[:-1])
            r=subprocess.run(args,text=True,capture_output=True,timeout=5)
            self.assertEqual((r.returncode,r.stdout),(2,""))
            self.assertNotIn("Traceback",r.stderr)

    def test_oversized_regular_file_and_fifo_reject(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"large"
            with p.open("wb") as fd: fd.truncate(MAX_FILE+1)
            with self.assertRaises(InventoryError): inspect_file(p)
            if hasattr(os,"mkfifo"):
                fifo=Path(tmp)/"pipe"; os.mkfifo(fifo)
                with self.assertRaises(InventoryError): inspect_file(fifo)


if __name__=="__main__":
    unittest.main()
