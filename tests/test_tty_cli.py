from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOLS=Path(__file__).resolve().parents[1]/"tools"
sys.path.insert(0,str(TOOLS))
from make_tty_fixture import image


class TtyCliTests(unittest.TestCase):
    def invoke(self, program, mode):
        with tempfile.TemporaryDirectory() as tmp:
            f=Path(tmp)/"tty.elf";data=image(program,mode.endswith("-v1"));f.write_bytes(data)
            r=subprocess.run([BIN,mode,str(f)],capture_output=True,timeout=10)
            self.assertEqual(f.read_bytes(),data)
            return r.returncode,r.stdout,r.stderr

    def test_guest_tty_and_written_count(self):
        for mode in ("--lv2","--lv2-v1"):
            with self.subTest(mode=mode):
                rc,out,err=self.invoke("hello",mode)
                self.assertEqual(rc,0,err)
                self.assertEqual(out.splitlines(),[b"stop=guest-exit pc=0x103c opcode=0x44000002 retired=15",
                    br'lv2.tty.channel=1 bytes=14 text="Hello, world!\n"',b"lv2.exit_status=0"])

    def test_binary_output_never_contains_terminal_escape(self):
        rc,out,err=self.invoke("binary","--lv2"); self.assertEqual(rc,0,err)
        self.assertIn(br'text="A\x00\x1b[31m\n\xff\r\t\\\"Z"',out)
        self.assertNotIn(bytes([27]),out); self.assertNotIn(bytes([0]),out); self.assertNotIn(bytes([255]),out)

    def test_limited_preview_includes_real_count(self):
        rc,out,err=self.invoke("preview","--lv2");self.assertEqual(rc,0,err)
        self.assertIn(b'bytes=300 text="'+b'X'*256+b'" omitted=44',out)

    def test_capture_cap_reports_not_guest_exit(self):
        rc,out,err=self.invoke("cap","--lv2");self.assertEqual(rc,1,err)
        self.assertIn(b"stop=model-limit",out)
        self.assertIn(b"lv2.tty.limit_bytes=16384",out)
        self.assertIn(b"bytes=16384",out)
        self.assertNotIn(b"lv2.exit_status=",out)
        self.assertLess(len(out),700)

    def test_raw_mode_does_not_capture(self):
        rc,out,err=self.invoke("hello","--elf");self.assertEqual(rc,0,err)
        self.assertIn(b"stop=syscall",out);self.assertNotIn(b"lv2.tty",out)


if __name__=="__main__":
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
