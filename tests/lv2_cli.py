#!/usr/bin/env python3
"""Exercise the actual CLI with self-generated plaintext ELF fixtures."""
import hashlib
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from make_fixture import elf_image
from make_cell_thread_fixture import image as cell_thread_image


class Lv2CliTests(unittest.TestCase):
    def run_program(self, program, mode="--lv2", budget=None):
        with tempfile.TemporaryDirectory() as tmp:
            sample = Path(tmp, "sample.elf")
            sample.write_bytes(elf_image(mode.endswith("-v1"), program))
            args = [str(BIN), mode, str(sample)]
            if budget is not None:
                args.append(str(budget))
            return subprocess.run(args, text=True, capture_output=True, timeout=10, check=False)

    def test_cell_lv2_empty_headers_and_real_tls_blocker(self):
        # Original fixture; the optional public probe takes an external ELF.
        original = elf_image(False, "lv2-exit")
        for tls in (False, True):
            with self.subTest(tls=tls), tempfile.TemporaryDirectory() as tmp:
                image = bytearray(original)
                image[7] = 0x66
                tail = bytes(image[256:]); image[256:] = b""
                # Shift the code to a 256-byte-aligned file offset to leave room
                # for extra program headers; guest addresses do not change.
                code_at = 512
                struct.pack_into(">Q",image,64+8,code_at)
                headers = []
                for flags in (4,6,0x06600006):
                    headers.append(struct.pack(">IIQQQQQQ",1,flags,code_at+len(tail),0,0,0,0,65536))
                if tls:
                    headers.append(struct.pack(">IIQQQQQQ",7,4,code_at+len(tail),0x2000,0x2000,0,4,4))
                struct.pack_into(">H",image,56,1+len(headers))
                image[120:]=b"".join(headers)
                sample=Path(tmp,"original.elf"); sample.write_bytes(image.ljust(code_at,b"\0")+tail)
                result=subprocess.run([BIN,"--lv2",sample],text=True,capture_output=True,timeout=10)
                if tls:
                    self.assertEqual((result.returncode,result.stdout,result.stderr),(1,"",
                        "PT_TLS thread-local storage is not supported: phdr=4 filesz=0 memsz=4\n"))
                else:
                    self.assertEqual((result.returncode,result.stdout,result.stderr),(0,
                        "stop=guest-exit pc=0x1010 opcode=0x44000002 retired=5\nlv2.exit_status=0\n",""))

    def test_format_diagnostics_on_launch_routes(self):
        # All input bytes come from owned fixtures; names are deliberately
        # misleading, since the loader must classify content rather than suffix.
        owned_elf = cell_thread_image()
        cases = (
            (b"", "input size outside allowed range"),
            (b"S", "truncated executable format signature; guest not started"),
            (b"\x7fEL", "truncated executable format signature; guest not started"),
            (b"SCE\0", "SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started"),
            (b"SCE\0" + owned_elf, "SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started"),
            (b"SCE!" + owned_elf, "unrecognized executable signature; expected a plaintext ELF file; guest not started"),
            (owned_elf[:63], "incomplete or unsupported ELF64 header; guest not started"),
            (b"\0" + owned_elf, "unrecognized executable signature; expected a plaintext ELF file; guest not started"),
        )
        with tempfile.TemporaryDirectory() as tmp:
            for i, (data, error) in enumerate(cases):
                sample = Path(tmp, f"owned-{i}.elf")
                sample.write_bytes(data)
                for mode in ("--elf", "--lv2-cell-page-ramfs-summary"):
                    with self.subTest(case=i, mode=mode):
                        result = subprocess.run([BIN, mode, sample, "100000"], text=True,
                                                capture_output=True, timeout=10, check=False)
                        self.assertEqual((result.returncode, result.stdout, result.stderr),
                                         (1, "", error + "\n"))
            valid = Path(tmp, "owned.bin")
            valid.write_bytes(owned_elf)
            result = subprocess.run([BIN, "--lv2-cell-page-ramfs-summary", valid, "100000"],
                                    text=True, capture_output=True, timeout=10, check=False)
            self.assertEqual((result.returncode, result.stderr), (0, ""))
            self.assertEqual(result.stdout.splitlines(), [
                "prx.imports=3 supported=1",
                "stop=guest-exit pc=0x180bc opcode=0x44000002 retired=64",
                "lv2.ramfs.path=/app_home/output.txt exists=0 open=0 bytes=0 opens=0 writes=0 closes=0",
                "prx.calls=1",
                "ppu.main_tls_initialized=1",
                "lv2.exit_status=0",
            ])

    def test_sce_outer_metadata_only(self):
        # Owned inert synthetic header and opaque trailing bytes. This is
        # not a signed executable, and no payload is generated/interpreted.
        def specimen(version=2, kind=1, header_extent=48, tail=bytes(32)):
            outer=bytearray(32)
            outer[:4]=b"SCE\0"
            struct.pack_into(">I",outer,4,version)
            struct.pack_into(">H",outer,10,kind)
            struct.pack_into(">Q",outer,16,header_extent)
            return bytes(outer)+tail
        def expected(status,version,kind,size,bounds):
            return (f"preflight.profile=sce-header stage=outer-header status={status} guest_started=0 retired=0\n"
                    f"sce.header_version={version} type={kind} file_bytes={size} header_bounds={bounds}\n")
        unsupported="SCE/SELF-family container remains unverified and unsupported for execution\n"
        with tempfile.TemporaryDirectory() as tmp:
            file=Path(tmp,"owned metadata.bin")
            def run(blob):
                file.write_bytes(blob)
                r=subprocess.run([BIN,"--sce-header-preflight",file],text=True,capture_output=True,timeout=10,check=False)
                self.assertEqual(file.read_bytes(),blob)
                return r.returncode,r.stdout,r.stderr
            def reject(blob,reason):
                self.assertEqual(run(blob),(1,
                    "preflight.profile=sce-header stage=outer-header status=rejected guest_started=0 retired=0\n",reason+"\n"))
            full=specimen()
            self.assertEqual(run(full),(1,expected("outer-header-observed",2,1,64,"within-file"),unsupported))
            # Arbitrary opaque bytes after the outer header, and bytes of
            # fields intentionally not interpreted, cannot alter the result.
            changed=bytearray(specimen(tail=bytes(range(32))))
            for begin,end in ((8,10),(12,16),(24,32)):
                changed[begin:end]=b"\xff"*(end-begin)
            self.assertEqual(run(changed),run(full))
            for n in range(32):
                reject(full[:n],"truncated SCE signature" if n<4 else "truncated SCE outer header")
            reject(b"SCE!"+full[4:],"not an SCE-family signature")
            reject(cell_thread_image(),"not an SCE-family signature")
            for version,kind in ((0,1),(1,1),(3,1),(0xffffffff,1),(2,0),(2,2),(2,0xffff)):
                self.assertEqual(run(specimen(version,kind)),(1,
                    expected("unsupported-layout",version,kind,64,"within-file"),unsupported))
            for extent in (0,1,31,65,0xffffffffffffffff):
                self.assertEqual(run(specimen(header_extent=extent)),(1,
                    expected("invalid-header-bounds",2,1,64,"invalid"),unsupported))
            for extent in (32,64):
                self.assertEqual(run(specimen(header_extent=extent)),(1,
                    expected("outer-header-observed",2,1,64,"within-file"),unsupported))
            # Large sparse metadata-only specimen: no guest image allocation
            # or ordinary ELF input-size allowance is involved in this route.
            file.write_bytes(full)
            with file.open("r+b") as f:f.truncate(64*1024*1024+1)
            r=subprocess.run([BIN,"--sce-header-preflight",file],text=True,capture_output=True,timeout=10,check=False)
            self.assertEqual((r.returncode,r.stdout,r.stderr),(1,
                expected("outer-header-observed",2,1,64*1024*1024+1,"within-file"),unsupported))
            self.assertEqual(file.stat().st_size,64*1024*1024+1)
            with file.open("rb") as f:self.assertEqual(f.read(64),full)
            # The same bounded synthetic header never starts a guest under
            # either existing ELF launch route or either preflight route.
            file.write_bytes(full)
            launch_error="SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started\n"
            for mode in ("--elf","--lv2-cell-page-ramfs-summary"):
                r=subprocess.run([BIN,mode,file,"100000"],text=True,capture_output=True,timeout=10,check=False)
                self.assertEqual((r.returncode,r.stdout,r.stderr),(1,"",launch_error))
            for mode,profile in (("--elf-preflight-cell","cell"),("--elf-preflight-cell-sparse","cell-sparse")):
                r=subprocess.run([BIN,mode,file],text=True,capture_output=True,timeout=10,check=False)
                self.assertEqual((r.returncode,r.stdout,r.stderr),(1,
                    f"preflight.profile={profile} stage=elf-image status=rejected guest_started=0 retired=0\n",launch_error))
            r=subprocess.run([BIN,"--lv2-cell-sparse-startup-082",file],text=True,capture_output=True,timeout=10,check=False)
            self.assertEqual((r.returncode,r.stdout,r.stderr),(1,
                "startup.profile=cell-sparse-082 status=rejected guest_started=0 retired=0\n",
                "not a pinned plaintext sparse startup fixture\n"))
            for path in (Path(tmp,"missing"),Path(tmp)):
                r=subprocess.run([BIN,"--sce-header-preflight",path],text=True,capture_output=True,timeout=10,check=False)
                self.assertEqual((r.returncode,r.stdout,r.stderr),(1,
                    "preflight.profile=sce-header stage=outer-header status=rejected guest_started=0 retired=0\n",
                    "cannot open regular input\n"))
            r=subprocess.run([BIN,"--sce-header-preflight",file,"1000"],text=True,capture_output=True,timeout=10,check=False)
            self.assertEqual((r.returncode,r.stdout),(2,""))
            self.assertIn("outer metadata only; execution unsupported",r.stderr)

    def test_explicit_cell_image_preflight(self):
        # Owned compact ELF with low code/data, high static RO/RW loads,
        # a compact high RO entry descriptor and pure-NOBITS TLS extent.
        # Only the image is inspected; no instruction/import can execute.
        sparse = bytearray(0x40004)
        sparse[:16] = b"\x7fELF\x02\x02\x01\x66".ljust(16, b"\0")
        struct.pack_into(">HHIQQQIHHHHHH", sparse, 16, 2, 21, 1, 0x10000000,
                         64, 0, 0, 64, 56, 6, 0, 0, 0)
        for i, ph in enumerate((
            (1, 5, 0x10000, 0x10000, 0x10000, 8, 8, 0x10000),
            (1, 6, 0x20000, 0x20000, 0x20000, 16, 16, 0x10000),
            (1, 0x00400004, 0x30000, 0x10000000, 0x10000000, 8, 16, 0x10000),
            (1, 0x00600006, 0x40000, 0x10010000, 0x10010000, 4, 32, 0x10000),
            (7, 4, 0x20010, 0x20010, 0x20010, 0, 16, 8),
            (0x60000001, 0, 0, 0, 0, 0, 0, 8),
        )):
            struct.pack_into(">IIQQQQQQ", sparse, 64 + i * 56, *ph)
        struct.pack_into(">II", sparse, 0x10000, 0x3860002a, 0x44000002)
        struct.pack_into(">II", sparse, 0x30000, 0x10000, 0x20000)
        struct.pack_into(">I", sparse, 0x40000, 0x12345678)
        with tempfile.TemporaryDirectory() as tmp:
            def run(profile, data, *extra):
                file = Path(tmp, "owned image.bin")
                file.write_bytes(data)
                return subprocess.run([BIN, "--elf-preflight-" + profile, file, *extra],
                                      text=True, capture_output=True, timeout=10, check=False)

            def status(profile, result):
                return (f"preflight.profile={profile} stage=elf-image status={result} "
                        "guest_started=0 retired=0\n")

            def reject(profile, data, error):
                r = run(profile, data)
                self.assertEqual((r.returncode, r.stdout, r.stderr),
                                 (1, status(profile, "rejected"), error + "\n"))

            compact = cell_thread_image()
            r = run("cell", compact)
            self.assertEqual((r.returncode, r.stdout, r.stderr), (0,
                status("cell", "validated-image-only") +
                "preflight.entry=0x18000 toc=0x1354 tls_va=0x23020 tls_filesz=4 tls_memsz=12 sparse_image=0\n", ""))
            r = run("cell-sparse", sparse)
            self.assertEqual((r.returncode, r.stdout, r.stderr), (0,
                status("cell-sparse", "validated-image-only") +
                "preflight.entry=0x10000 toc=0x20000 tls_va=0x20010 tls_filesz=0 tls_memsz=16 sparse_image=1\n", ""))
            reject("cell", sparse, "invalid PT_LOAD file or guest memory range")
            reject("cell-sparse", compact, "sparse image profile requires high data")
            reject("cell-sparse", b"SCE\0", "SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started")
            reject("cell", b"\x7fELF", "incomplete or unsupported ELF64 header; guest not started")
            bounds = "invalid PT_LOAD file or guest memory range"
            for i, (offset, fmt, value, error) in enumerate((
                (64+2*56+4, ">I", 0x00400005, bounds), # executable high image
                (64+2*56+8, ">Q", 0x30001, "invalid PT_LOAD alignment"),
                (64+2*56+24, ">Q", 0x10000008, bounds), # changed physical address
                (64+2*56+40, ">Q", 7, bounds), # memsz < filesz
                (64+3*56+40, ">Q", 0x01000001, "sparse image backing exceeds bounded profile"),
                (64+4*56+32, ">Q", 1, "TLS template not inside one readable PT_LOAD"),
                (64+5*56+48, ">Q", 2, "unsupported CELL_LV2 primary process parameters"),
                (0x30000, ">I", 0x10008, "entry is not a file-backed executable instruction"),
                (64+2*56, ">I", 2, "PT_DYNAMIC/PT_INTERP dynamic linking is not supported"),
            )):
                with self.subTest(mutation=i):
                    changed = bytearray(sparse)
                    struct.pack_into(fmt, changed, offset, value)
                    reject("cell-sparse", changed, error)
            missing = Path(tmp, "missing.elf")
            r = subprocess.run([BIN, "--elf-preflight-cell-sparse", missing], text=True,
                               capture_output=True, timeout=10, check=False)
            self.assertEqual((r.returncode, r.stdout, r.stderr),
                             (1, status("cell-sparse", "rejected"), "cannot open input\n"))
            too_large = Path(tmp, "too large.elf")
            with too_large.open("wb") as f:
                f.truncate(64 * 1024 * 1024 + 1)
            r = subprocess.run([BIN, "--elf-preflight-cell-sparse", too_large], text=True,
                               capture_output=True, timeout=10, check=False)
            self.assertEqual((r.returncode, r.stdout, r.stderr),
                             (1, status("cell-sparse", "rejected"), "input size outside allowed range\n"))
            r = run("cell-sparse", sparse, "1000")
            self.assertEqual((r.returncode, r.stdout), (2, ""))
            self.assertIn("validate image only; no guest execution", r.stderr)

    def test_pinned_sparse_startup_082(self):
        # Owned compact ELF plus one exact high RO descriptor load. The
        # guest verifies its pre-entry TLS word before issuing real exit.
        owned = bytearray(cell_thread_image())
        owned.extend(bytes(0x10008-len(owned)))
        ph = struct.unpack_from(">Q", owned, 32)[0]
        count = struct.unpack_from(">H", owned, 56)[0]
        struct.pack_into(">H", owned, 56, count+1)
        struct.pack_into(">IIQQQQQQ", owned, ph+56*count, 1, 0x00400004,
                         0x10000, 0x10000000, 0x10000000, 8, 8, 0x10000)
        struct.pack_into(">Q", owned, 24, 0x10000000)
        struct.pack_into(">II", owned, 0x10000, 0x18000, 0x1354)
        struct.pack_into(">8I", owned, 0x800, 0x806d9000, 0x2c031357, 0x4082000c,
                         0x38600000, 0x48000008, 0x38600009, 0x39600003, 0x44000002)
        self.assertEqual(hashlib.sha256(owned).hexdigest(),
                         "ebc2d307b5780872201208b2cb220e2e2e6cfaf362cf9d962cad556738813d62")
        mode = "--lv2-cell-sparse-startup-082"
        with tempfile.TemporaryDirectory() as tmp:
            sample=Path(tmp,"owned startup.bin")
            def run(blob, *args):
                sample.write_bytes(blob)
                return subprocess.run([BIN,mode,sample,*args],text=True,capture_output=True,timeout=10,check=False)
            status="startup.profile=cell-sparse-082 fixture=owned-regression status=running guest_started=1 budget="
            final="startup.imports_bound=3 calls=0 tls_ready=1 gcm_context=0 accepted_publications=0\n"
            r=run(owned)
            self.assertEqual((r.returncode,r.stdout,r.stderr),(0,status+"100000\n"+
                "stop=guest-exit pc=0x1801c opcode=0x44000002 retired=7\n"+final+"lv2.exit_status=0\n",""))
            for budget in (1,3,6):
                r=run(owned,str(budget))
                self.assertEqual((r.returncode,r.stdout,r.stderr),(1,status+str(budget)+"\n"+
                    f"stop=budget pc=0x{(0x18004 if budget==1 else 0x1800c if budget==3 else 0x1801c):x} opcode=0x00000000 retired={budget}\n"+final,""))
            # Exact digest pin: mutation in both code and nonloaded data is
            # refused before any guest process setup. No extension fallback.
            mutated=[]
            for offset in (0x800,0x10000,0x5000):
                changed=bytearray(owned);changed[offset]^=1;mutated.append(changed)
            for blob in (*mutated,owned+b"\0",owned[:-1],cell_thread_image(),b"SCE\0"):
                r=run(blob)
                self.assertEqual((r.returncode,r.stdout,r.stderr),(1,
                    "startup.profile=cell-sparse-082 status=rejected guest_started=0 retired=0\n",
                    "not a pinned plaintext sparse startup fixture\n"))
            for budget in ("0","-1","100001","bogus","18446744073709551616"):
                r=run(owned,budget)
                self.assertEqual((r.returncode,r.stdout),(2,""))
                self.assertIn("pinned plaintext diagnostic only; max 100000",r.stderr)
            # The normal run route still refuses sparse high data. Explicit
            # image preflight still performs validation alone, not execution.
            sample.write_bytes(owned)
            r=subprocess.run([BIN,"--lv2-cell-page-ramfs-summary",sample,"100000"],text=True,capture_output=True,timeout=10)
            self.assertEqual((r.returncode,r.stdout,r.stderr),(1,"","invalid PT_LOAD file or guest memory range\n"))
            r=subprocess.run([BIN,"--elf-preflight-cell-sparse",sample],text=True,capture_output=True,timeout=10)
            self.assertEqual((r.returncode,r.stderr),(0,""))
            self.assertIn("status=validated-image-only guest_started=0 retired=0",r.stdout)

    def test_virtual_clock_read_from_elf(self):
        for mode in ("--lv2", "--lv2-v1"):
            with self.subTest(mode=mode):
                r = self.run_program("lv2-clock", mode)
                self.assertEqual(r.returncode, 0, (r.stdout, r.stderr))
                self.assertEqual(r.stdout.splitlines(), [
                    "stop=guest-exit pc=0x1050 opcode=0x44000002 retired=20",
                    "lv2.virtual_us=1000023",
                    "lv2.exit_status=0",
                ])

    def test_wait_boundary_does_not_restore_the_budget(self):
        r = self.run_program("lv2-clock", budget=3)
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=timer-wait pc=0x1008 opcode=0x44000002 retired=3",
            "lv2.wait_until_us=1000000",
        ])
        r = self.run_program("lv2-clock", budget=4)
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=budget pc=0x1010 opcode=0x00000000 retired=4",
            "lv2.virtual_us=1000000",
        ])

    def test_heap_guest_roundtrip(self):
        for mode in ("--lv2", "--lv2-v1"):
            with self.subTest(mode=mode):
                r = self.run_program("lv2-heap", mode)
                self.assertEqual(r.returncode, 0, (r.stdout, r.stderr))
                self.assertIn("lv2.exit_status=0", r.stdout.splitlines())

    def test_heap_guest_faults_on_stale_load(self):
        r = self.run_program("lv2-heap-stale")
        self.assertEqual(r.returncode, 1, (r.stdout, r.stderr))
        self.assertIn("stop=memory-fault", r.stdout)
        self.assertIn("opcode=0x81060000", r.stdout)
        self.assertNotIn("exit_status=", r.stdout)

    def test_heap_cannot_write_into_rx_segment(self):
        r = self.run_program("lv2-heap-readonly")
        self.assertEqual(r.returncode, 0, (r.stdout, r.stderr))
        self.assertIn("lv2.exit_status=0", r.stdout.splitlines())

    def test_return_then_exit(self):
        for mode in ("--lv2", "--lv2-v1"):
            with self.subTest(mode=mode):
                r = self.run_program("lv2-exit", mode)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(r.stdout.splitlines(), [
                    "stop=guest-exit pc=0x1010 opcode=0x44000002 retired=5",
                    "lv2.exit_status=0",
                ])

    def test_raw_mode_remains_opt_in(self):
        r = self.run_program("lv2-exit", "--elf")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=syscall pc=0x1004 opcode=0x44000002 retired=2",
            "ppu.r3=0",
        ])

    def test_unhandled_call_is_diagnostic_and_fails(self):
        r = self.run_program("lv2-unknown")
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=unhandled-syscall pc=0x1004 opcode=0x44000002 retired=2",
            "lv2.unhandled_id=1234",
        ])

    def test_guest_nonzero_status_is_signed_and_explicit(self):
        r = self.run_program("lv2-nonzero")
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertIn("lv2.exit_status=-2", r.stdout.splitlines())

    def test_budget_is_not_reset_after_getpid(self):
        r = self.run_program("lv2-exit", budget=2)
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=budget pc=0x1008 opcode=0x00000000 retired=2",
        ])


if __name__ == "__main__":
    BIN = Path(sys.argv.pop(1)).resolve()
    unittest.main()

