#!/usr/bin/env python3
"""Private image-only SPU preflight; actual loader, no guest instructions."""
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from make_spu_fixture import spu_image

MODES = ("spu", "spu-legacy-name")

def noted_image(legacy):
    image = bytearray(spu_image())
    note = len(image)
    desc = b"0123456789ABCDEFGHIJKLMNOPQRSTUV" if legacy else b"probe\0\0\0"
    record = struct.pack(">III", 8, len(desc), 1) + b"SPUNAME\0" + desc
    sh = (note + len(record) + 15) & ~15
    image.extend(record)
    image.extend(bytes(sh + 80 - len(image)))
    struct.pack_into(">I", image, 32, sh)
    struct.pack_into(">H", image, 44, 3)
    struct.pack_into(">HHH", image, 46, 40, 2, 0)
    struct.pack_into(">IIIIIIII", image, 116, 4, note, 0, 0, len(record), len(record) if legacy else 0, 4, 16)
    struct.pack_into(">IIIIIIIIII", image, sh + 40, 0, 7, 0, 0, note, len(record), 0, 0, 16, 0)
    return bytes(image)

class SpuPreflightTests(unittest.TestCase):
    def run_image(self, profile, image, *extra):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'owned image.bin'; path.write_bytes(image)
            result = subprocess.run([BIN, '--elf-preflight-' + profile, path, *extra], cwd=tmp,
                                    text=True, capture_output=True, timeout=10)
            self.assertEqual(path.read_bytes(), image)
            self.assertEqual([p.name for p in Path(tmp).iterdir()], [path.name])
            return result
    @staticmethod
    def status(profile, result):
        return f'preflight.profile={profile} stage=elf-image status={result} guest_started=0 retired=0\n'
    def accept(self, profile, image):
        r = self.run_image(profile, image)
        entry = struct.unpack_from('>I', image, 24)[0]
        expected = self.status(profile, 'validated-image-only') + (
            f'preflight.entry=0x{entry:x} file_bytes={len(image)} local_store_bytes=262144\n')
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, expected, ''))
    def reject(self, profile, image, reason):
        r = self.run_image(profile, image)
        self.assertEqual((r.returncode, r.stdout, r.stderr), (1, self.status(profile, 'rejected'), reason+'\n'))
    def test_explicit_canonical_legacy_and_budget(self):
        plain = spu_image()
        for profile in MODES:
            for image in (plain, noted_image(False)):
                self.accept(profile, image)
            r = self.run_image(profile, plain, '1')
            self.assertEqual((r.returncode, r.stdout), (2, ''))
            self.assertIn('validate image only; no guest execution', r.stderr)
        self.reject('spu', noted_image(True), 'spu-elf: unsupported section type or attributes (index 1)')
        self.accept('spu-legacy-name', noted_image(True))
    def test_image_validation_is_not_instruction_validation(self):
        # The entry may point at the fixture's original marker word; no
        # interpreter behavior or instruction support is needed for preflight.
        image=bytearray(spu_image());struct.pack_into('>I',image,24,0x100)
        for profile in MODES:
            self.accept(profile,bytes(image))
            self.accept(profile,spu_image()+bytes(4*1024*1024-len(spu_image())))
    def test_malformed_headers_and_ranges(self):
        for profile in MODES:
            for offset, fmt, value, reason in (
                (4, '>B', 2, 'expected big-endian ELF32 version 1'),
                (7, '>B', 1, 'expected OSABI NONE, ABI version 0 and zero SPU flags'),
                (18, '>H', 21, 'expected static SPU ET_EXEC'),
                (24, '>I', 0x101, 'entry is not a file-backed executable instruction'),
                (44, '>H', 0, 'invalid or unsupported program header table'),
                (52+16, '>I', 0xfffffff0, 'invalid PT_LOAD file range (index 0)'),
                (52+8, '>I', 0x40000, 'PT_LOAD does not fit in SPU local store (index 0)')):
                with self.subTest(profile=profile, offset=offset):
                    image=bytearray(spu_image());struct.pack_into(fmt,image,offset,value)
                    self.reject(profile, bytes(image), 'spu-elf: '+reason)
            canonical=bytearray(noted_image(False));canonical[len(spu_image())+27]=1
            self.reject(profile, bytes(canonical), 'spu-elf: unsupported section type or attributes (index 1)')
            legacy=bytearray(noted_image(True));legacy[len(spu_image())+21]=0xff
            self.reject(profile, bytes(legacy), 'spu-elf: unsupported section type or attributes (index 1)')
    def test_input_signature_and_bounds(self):
        for profile in MODES:
            for image, reason in (
                (b'', 'input size outside allowed range'),
                (b'\x7fELF', 'spu-elf: expected plaintext ELF32 magic and complete header'),
                (b'opaque text' * 8, 'spu-elf: expected plaintext ELF32 magic and complete header'),
                (b'SCE\0' + bytes(60), 'SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started'),
                (spu_image()+bytes(4*1024*1024+1-len(spu_image())), 'input size outside allowed range')):
                self.reject(profile, image, reason)
            with tempfile.TemporaryDirectory() as tmp:
                r=subprocess.run([BIN, '--elf-preflight-'+profile, tmp], text=True, capture_output=True, timeout=10)
                self.assertEqual((r.returncode, r.stdout, r.stderr),(1,self.status(profile,'rejected'),'cannot open input\n'))

if __name__ == '__main__':
    BIN=Path(sys.argv.pop(1)).resolve();unittest.main()
