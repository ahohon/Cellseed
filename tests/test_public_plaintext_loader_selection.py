#!/usr/bin/env python3
"""Selection policy regression: missing/wrong-pin fixtures cannot become silent skips."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

VERIFIER=Path(__file__).resolve().parents[1]/'tools'/'verify_public_plaintext_loader_profiles.py'
FIRST='sys_event_flag.ppu.elf'
SECOND='sys_semaphore.ppu.elf'

class Selection(unittest.TestCase):
    def run_verifier(self, directory, *args):
        # The real verifier must reject invalid selection/fixture identity
        # before invoking an emulator. Its executable path need only exist.
        return subprocess.run([sys.executable,'-B',VERIFIER,sys.executable,directory,*args],
                              capture_output=True,text=True,timeout=10)

    def assert_rejection(self, r, status, message):
        self.assertEqual(r.returncode,status)
        self.assertEqual(r.stdout,'')
        self.assertIn(message,r.stderr)
        self.assertNotIn('PASS',r.stderr)

    def test_default_requires_original_matrix(self):
        with tempfile.TemporaryDirectory() as d:
            self.assert_rejection(self.run_verifier(d),1,f'missing selected fixture: {FIRST}')

    def test_named_missing_is_not_skipped(self):
        with tempfile.TemporaryDirectory() as d:
            directory=Path(d)
            (directory/FIRST).write_bytes(b'independent unselected negative')
            self.assert_rejection(self.run_verifier(directory,'--only',SECOND),1,
                                  f'missing selected fixture: {SECOND}')
            (directory/SECOND).mkdir()
            self.assert_rejection(self.run_verifier(directory,'--only',SECOND),1,
                                  f'missing selected fixture: {SECOND}')

    def test_wrong_digest_precedes_any_guest_execution(self):
        with tempfile.TemporaryDirectory() as d:
            directory=Path(d)
            (directory/FIRST).write_bytes(b'independent selected negative, not pinned')
            r=self.run_verifier(directory,'--only',FIRST,'--only',SECOND)
            self.assert_rejection(r,1,f'{FIRST}: identity mismatch')

    def test_unknown_duplicate_and_empty_selection(self):
        with tempfile.TemporaryDirectory() as d:
            for args,error in ((('--only','other.elf'),'invalid choice'),
                               (('--only',FIRST,'--only',FIRST),'duplicate --only fixture'),
                               (('--only',),'expected one argument')):
                with self.subTest(args=args):
                    self.assert_rejection(self.run_verifier(d,*args),2,error)

if __name__=='__main__':unittest.main()
