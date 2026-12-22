#!/usr/bin/env python3
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from make_ppu_thread_tls_fixture import image
EXE=Path(sys.argv.pop(1)).resolve()
class Test(unittest.TestCase):
    def run_case(self,mode,budget,code,lines,slice_=None,stderr=''):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'own.elf';raw=image(mode);p.write_bytes(raw)
            args=[EXE,p,str(budget)]
            if slice_:args.append(str(slice_))
            r=subprocess.run(args,cwd=d,capture_output=True,text=True,timeout=15)
            self.assertEqual(r.returncode,code);self.assertEqual(r.stderr,stderr)
            self.assertEqual(r.stdout.splitlines(),lines)
            self.assertEqual(os.listdir(d),['own.elf']);self.assertEqual(p.read_bytes(),raw)
    def test_completed_and_slice_invariant(self):
        for slice_ in (None,1,7,19):
            self.run_case('normal',1000,0,['stop=guest-exit retired=120 parent=67 worker=53 creates=1 joins=1 blocked_joins=1 exits=1','id=0x1000002 join=0x47 shared=0x2222 worker_stack=0xd0102000 stack_live=0','tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x2222 worker_final_bss=0x4444 worker_tls_live=0 guards=1'],slice_)
    def test_rejected_create_rollback(self):
        for mode in ('detached','bad-descriptor'):
            self.run_case(mode,1000,1,['stop=model-limit retired=34 parent=34 worker=0 creates=0 joins=0 blocked_joins=0 exits=0','id=0x1122334455667788 join=0x8877665544332211 shared=0x0 worker_stack=0x0 stack_live=0','tls main=0x1111 main_bss=0x3333 worker_init=0x0 worker_init_bss=0x0 worker_final=0x0 worker_final_bss=0x0 worker_tls_live=0 guards=1'])
    def test_worker_fault_no_join(self):
        self.run_case('worker-fault',1000,1,['stop=worker-fault retired=98 parent=47 worker=51 creates=1 joins=0 blocked_joins=1 exits=0','id=0x1000002 join=0x8877665544332211 shared=0x2222 worker_stack=0xd0102000 stack_live=1','tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x0 worker_final_bss=0x0 worker_tls_live=1 guards=1'])
    def test_bad_tls(self):
        self.run_case('bad-tls',1000,2,[],stderr='own compact TLS fixture load/import\n')
    def test_wait_budget_no_completion(self):
        self.run_case('normal',80,1,['stop=budget retired=80 parent=47 worker=33 creates=1 joins=0 blocked_joins=1 exits=0','id=0x1000002 join=0x8877665544332211 shared=0x2222 worker_stack=0xd0102000 stack_live=1','tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x0 worker_final_bss=0x0 worker_tls_live=1 guards=1'])
if __name__=='__main__':unittest.main()
