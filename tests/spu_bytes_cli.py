#!/usr/bin/env python3
"""Exercise real SPU ELF words through the CLI; oracle works on byte arrays."""
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from make_spu_pixel_fixture import image, pixel_image

STOP = 0x2123
REG = (125, 126, 127)
def rrr(op, d, a, b, c): return (op<<28) | (d<<21) | (b<<14) | (a<<7) | c
def rr(op, d, a, b): return (op<<21) | (b<<14) | (a<<7) | d
def ri10(op, d, a, imm): return (op<<24) | ((imm&1023)<<14) | (a<<7) | d
def shuffle(a,b,c):
    pair = a + b
    return bytes(pair[x % 32] if x < 128 else [0,0,255,128][(x-128)//32] for x in c)
def select(a,b,c):
    return bytes((x ^ ((x ^ y) & m)) for x,y,m in zip(a,b,c))

class Bytes(unittest.TestCase):
    def execute(self, elf, budget=64, code=0):
        with tempfile.TemporaryDirectory() as td:
            path = Path(td)/"test.elf"
            path.write_bytes(elf)
            r = subprocess.run([BIN,"--spu-elf",str(path),str(budget)],capture_output=True,
                               text=True,timeout=10)
        self.assertEqual(r.returncode,code, r.stdout + r.stderr)
        output = next(l.split("=")[1] for l in r.stdout.splitlines() if l.startswith("spu.r3="))
        return struct.pack(">4I", *(int(x) for x in output.split(","))), r.stdout
    def calculate(self, data, word, dest):
        words = [0x42010001] + [ri10(0x34, r, 1, i) for i,r in enumerate(REG)] + [
            word,ri10(0x1c,3,dest,0),STOP]
        output, status = self.execute(image(words,b"".join(data)))
        self.assertIn("retired=7 ", status)
        return output
    def test_pixel_program_exact_and_budget(self):
        result, status = self.execute(pixel_image())
        self.assertEqual(result.hex(), "44221040707f0001beaddeef2200d001")
        self.assertIn("retired=8 ", status)
        before, status = self.execute(pixel_image(),budget=6,code=1)
        self.assertEqual(before.hex(),"10224440007f7001deadbeefd0002201")
        self.assertIn("stop=budget pc=0x118", status)
    def test_shuffle_all_256_controls_and_dest_aliases(self):
        a,b = bytes(range(0x21,0x31)), bytes(range(0xa1,0xb1))
        for base in range(0,256,16):
            c = bytes(range(base+15,base-1,-1))
            for d in (3,*REG):
                self.assertEqual(self.calculate([a,b,c],rrr(11,d,*REG),d),shuffle(a,b,c))
    def test_selb_nonbyte_masks_and_all_source_aliases(self):
        rng=random.Random(741)
        vectors = [bytes(rng.randrange(256) for _ in range(16)) for k in REG]
        for regs in (REG,(125,125,127),(125,126,125),(125,126,126),(127,127,127)):
            for d in (3,*regs):
                operands = [vectors[REG.index(r)] for r in regs]
                self.assertEqual(self.calculate(vectors,rrr(8,d,*regs),d),select(*operands))
    def test_ceqb_perbyte_in_place(self):
        a=bytes(range(16)); b=bytes(v if v%2 else 255 for v in a)
        for d in (125,126,3):
            self.assertEqual(self.calculate([a,b,a],rr(0x3d0,d,125,126),d),
                             bytes(255 if x==y else 0 for x,y in zip(a,b)))
        self.assertEqual(self.calculate([a,b,a],rr(0x3d0,125,125,125),125),bytes([255])*16)
    def test_ceqbi_ignores_high_two_bits_and_byte_sign(self):
        a=bytes([0,127,128,255])*4
        for high in range(4):
            for low in (0,127,128,255):
                self.assertEqual(self.calculate([a,a,a],ri10(0x7e,125,125,(high<<8)+low),125),
                                 bytes(255 if x==low else 0 for x in a))
    def test_self_modifying_local_store_refetches_words(self):
        # Interpreter check, not an SPU hardware synchronization guarantee.
        # Execute line at 0x120; overwrite it via STQA; execute the same address again.
        # Old line branches back to our loader. Patched line performs CEQBI and stops.
        words = [0x42010001, (0x060<<23)|((0x120>>2)<<7), ri10(0x34,6,1,0),
                 (0x041<<23)|((0x120>>2)<<7)|6, (0x060<<23)|((0x120>>2)<<7),
                 STOP,STOP,STOP, (0x060<<23)|((0x108>>2)<<7),STOP,STOP,STOP]
        patch = struct.pack(">4I",ri10(0x7e,3,3,0),STOP,0,0)
        output,status = self.execute(image(words,patch))
        self.assertEqual(output,bytes([255])*16)
        self.assertIn("stop=stop-and-signal pc=0x124",status)
    def test_unimplemented_major_opcode_traps_without_retiring(self):
        _, status = self.execute(image([0x90000000,STOP],bytes(16)),code=1)
        self.assertIn("stop=unsupported-instruction pc=0x100 opcode=0x90000000 retired=0",status)

if __name__ == "__main__":
    BIN=str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
