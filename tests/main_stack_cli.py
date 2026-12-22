"""Original guest code that relies on (does not synthesize) its incoming r1."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_cell_thread_fixture import v4_image,PH

def guest():
    # r20=original r1; check alignment, initial null back chain, and PPU
    # caller-save space at +104. Push two proper frames by real stdu and
    # restore them from memory using ld; do not hardcode any guest address.
    words=[];branches=[]
    def on_ne():branches.append(len(words));words.append(0)
    def xor_chk(a,b):
        words.append((31<<26)|(a<<21)|(18<<16)|(b<<11)|(316<<1)|1);on_ne()
    words.extend([0x7c340b78,0x7032000f]);on_ne() # mr r20,r1; andi. r18,r1,15
    words.extend([0xea410000,0x2c320000]);on_ne() # ld r18,0(r1); cmpdi r18,0
    words.extend([0x3a200789,0xfa210068,0xea410068]);xor_chk(17,18)
    words.extend([0xf821ff91,0x7c350b78,0xf821ff61,0xea410000]);xor_chk(18,21)
    words.extend([0xe8210000,0xe8210000]);xor_chk(1,20)
    words.extend([0x38600000,0x48000008]);fail=len(words)
    words.extend([0x38600009,0x39600003,0x44000002])
    for i in branches:words[i]=0x40820000|((fail-i)*4)
    d=bytearray(v4_image());struct.pack_into('>'+str(len(words))+'I',d,0x800,*words);return d

class StackTests(unittest.TestCase):
    def run_elf(self,d,budget='200',filename='entry.elf',mode='--lv2-cell-thread'):
        with tempfile.TemporaryDirectory() as td:
            f=Path(td)/filename;f.write_bytes(d)
            r=subprocess.run([BIN,mode,f,budget],capture_output=True,text=True,timeout=10)
            self.assertEqual(f.read_bytes(),d);return r
    def test_explicit_default_malloc_page_profile(self):
        for tag,wanted in (('--lv2-cell-page',0x10),('--lv2-cell-thread',0)):
            for expected in (0,0x10,0x01): # zero, 1MiB and 64KiB remain distinct
                d=guest()
                # Assemble full-width expected in r6; xor. against unmodified entry r12.
                w=[(15<<26)|(6<<21)|expected, (31<<26)|(12<<21)|(18<<16)|(6<<11)|(316<<1)|1,
                   0x4082000c,0x38600000,0x48000008,0x38600009,0x39600003,0x44000002]
                struct.pack_into('>'+str(len(w))+'I',d,0x800,*w)
                for empty in (False,True):
                    if empty:
                        struct.pack_into('>H',d,56,6)
                        struct.pack_into('>IIQQQQQQ',d,PH+5*56,0x60000001,0,0,0,0,0,0,1)
                    r=self.run_elf(d,mode=tag)
                    self.assertIn(f'lv2.exit_status={0 if expected==wanted else 9}',r.stdout)
                    self.assertEqual(r.returncode,0 if expected==wanted else 1)
        for row in ((0x60000001,0,0x200,0x10200,0x10200,32,32,4),(0x60000001,7,0,0,0,0,0,1)):
            d=guest();struct.pack_into('>H',d,56,6);struct.pack_into('>IIQQQQQQ',d,PH+5*56,*row)
            r=self.run_elf(d,mode='--lv2-cell-page')
            self.assertEqual((r.returncode,r.stdout),(1,''));self.assertIn('primary process parameters',r.stderr)
    def test_stack_prologue_and_epilogue(self):
        r=self.run_elf(guest());self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('stop=guest-exit',r.stdout);self.assertIn('prx.calls=0',r.stdout)
        self.assertIn('ppu.main_tls_initialized=0',r.stdout);self.assertIn('lv2.exit_status=0',r.stdout)
        n=int(r.stdout.split('retired=')[1].splitlines()[0])
        for i in range(1,n):
            r=self.run_elf(guest(),str(i));self.assertIn('stop=budget',r.stdout);self.assertIn(f'retired={i}\n',r.stdout)
    def test_tty_source_and_count_on_stack(self):
        from make_stack_tty_fixture import image
        r=self.run_elf(image())
        self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn(r'lv2.tty.channel=1 bytes=3 text="OK\n"',r.stdout.splitlines())
        self.assertIn('lv2.exit_status=0',r.stdout.splitlines())
    def test_guard_and_nonbaseline_process_params(self):
        for row in ((1,6,0,0,0,0,4,1),(1,6,0,0xd0001000,0xd0001000,0,4,1),
                    (0x60000001,0,0x200,0x10200,0x10200,32,32,4),
                    (0x60000001,0,0,0,0,0,0,8)):
            d=guest();struct.pack_into('>H',d,56,6);struct.pack_into('>IIQQQQQQ',d,PH+5*56,*row)
            r=self.run_elf(d);self.assertEqual((r.returncode,r.stdout),(1,''));self.assertTrue(r.stderr)
        d=guest();struct.pack_into('>H',d,56,6);struct.pack_into('>IIQQQQQQ',d,PH+5*56,0x60000001,0,0,0,0,0,0,1)
        self.assertEqual(self.run_elf(d).returncode,0)
    def test_real_default_args(self):
        for name in ('entry.elf','тест 🐈.elf'):
            with self.subTest(filename=name):self.check_args_basename(name)

    def check_args_basename(self,filename):
        # Distinct and writable argv/envp arrays with BE-u64 slots. The normal
        # invocation uses only the local filename entry.elf, not its host directory.
        d=guest();w=[];branches=[]
        def check(reg,imm):
            w.append((11<<26)|(1<<21)|(reg<<16)|imm);branches.append(len(w));w.append(0)
        def ins(op,rt,ra,di):w.append((op<<26)|(rt<<21)|(ra<<16)|(di&0xffff))
        check(3,1);check(6,0)
        ins(32,18,4,0);check(18,0);ins(58,17,4,0);ins(32,18,4,4)
        w.append((31<<26)|(17<<21)|(19<<16)|(18<<11)|(316<<1));check(19,0)
        ins(58,18,4,8);check(18,0);ins(58,18,5,0);check(18,0)
        ins(14,18,4,16)
        w.append((31<<26)|(18<<21)|(19<<16)|(5<<11)|(316<<1));check(19,0)
        for i,b in enumerate(filename.encode('utf-8')+b'\0'):
            ins(34,18,17,i);check(18,b)
        # Compact first pointer in place like the public CRT; string and env terminator survive.
        ins(36,17,4,0);ins(32,19,4,0);ins(34,18,19,0);check(18,filename.encode('utf-8')[0])
        ins(58,18,5,0);check(18,0)
        w.extend([0x38600000,0x48000008]);fail=len(w);w.extend([0x38600009,0x39600003,0x44000002])
        for i in branches:w[i]=0x40820000|((fail-i)*4)
        struct.pack_into('>'+str(len(w))+'I',d,0x800,*w)
        r=self.run_elf(d,'300',filename);self.assertEqual(r.returncode,0,r.stdout+r.stderr);self.assertIn('lv2.exit_status=0',r.stdout)
        self.assertIn('prx.calls=0',r.stdout)
    def test_null_page_remains_unmapped(self):
        d=guest()
        # Actual null address still faults; argv itself now has a real stack map.
        struct.pack_into('>I',d,0x800,0x80600000) # lwz r3,0(0)
        r=self.run_elf(d);self.assertEqual(r.returncode,1)
        self.assertIn('stop=memory-fault pc=0x18000 opcode=0x80600000 retired=0',r.stdout)
if __name__=='__main__':
    BIN=str(Path(sys.argv.pop(1)).resolve());unittest.main()
