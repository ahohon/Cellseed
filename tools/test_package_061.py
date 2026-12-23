#!/usr/bin/env python3
"""Self-contained packaging checks; no game files or downloads."""
import tempfile
import shutil
from pathlib import Path
import unittest
from unittest import mock
import zipfile
from package_061 import SOURCE_ROOTS, SOURCE_TOP, WINDOWS_BUILD_FILES, source_entries, windows_entries, write_zip, digest, generate_owned_fixtures, ROOT, write_windows_archives, validate_windows_union


class Packaging(unittest.TestCase):
    def test_source_selection_and_reproducibility(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            root = base / "repo"
            root.mkdir()
            for sub in SOURCE_ROOTS:
                (root / sub).mkdir()
            for name in SOURCE_TOP:
                (root / name).write_text("source metadata\n")
            good = root / "src/code.cpp"
            good.write_text("int main() {return 0;}\n")
            for name in ("src/other.ppu.elf", "src/result.log", "src/result.txt", "src/other.zip", "src/other.exe"):
                (root / name).write_bytes(b"not source")
            for d in ("src/build-manual", "tools/__pycache__", "tests/fixtures-public", "docs/qa-logs", "tools/.cache", "docs/tmp"):
                (root / d).mkdir()
                (root / d / "bad.cpp").write_bytes(b"not source")
            entries = source_entries(root)
            self.assertEqual(set(entries), set(SOURCE_TOP) | {"src/code.cpp"})
            a = base / "one.zip"
            b = base / "two.zip"
            self.assertEqual(write_zip(a, "Cellseed", entries), write_zip(b, "Cellseed", entries))
            self.assertEqual(a.read_bytes(), b.read_bytes())
            with zipfile.ZipFile(a) as z:
                self.assertIsNone(z.testzip())
                manifest = z.read("Cellseed/SHA256SUMS.txt").decode()
                for name in entries:
                    self.assertIn(digest(z.read("Cellseed/" + name)) + "  " + name + "\n", manifest)
                self.assertEqual(len(z.namelist()), len(entries) + 1)
            with self.assertRaises(FileExistsError):
                write_zip(a, "Cellseed", entries)
            (root / "src/fake.cpp").write_bytes(b"\x7fELF\x02\x02")
            with self.assertRaises(ValueError):
                source_entries(root)

    def test_compression_fallback_and_limit(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            payload = root / "fixture"
            payload.write_bytes(b"bounded-repeat" * 4000)
            files = {"qa/fixture.bin": payload}
            a = root / "compressed-a.zip"
            b = root / "compressed-b.zip"
            self.assertEqual(write_zip(a, "Release", files, max_bytes=4096),
                             write_zip(b, "Release", files, max_bytes=4096))
            self.assertEqual(a.read_bytes(), b.read_bytes())
            self.assertLessEqual(a.stat().st_size, 4096)
            with zipfile.ZipFile(a) as z:
                self.assertIsNone(z.testzip())
                self.assertEqual(z.read("Release/qa/fixture.bin"), payload.read_bytes())
                self.assertTrue(all(info.compress_type == zipfile.ZIP_DEFLATED for info in z.infolist()))
            c = root / "stored.zip"
            write_zip(c, "Release", files, max_bytes=100000)
            with zipfile.ZipFile(c) as z:
                self.assertTrue(all(info.compress_type == zipfile.ZIP_STORED for info in z.infolist()))
            with self.assertRaises(ValueError):
                write_zip(root / "too-small.zip", "Release", files, max_bytes=100)

    def test_measured_zip_size_exact(self):
        import random
        from package_061 import measure_windows_members, measured_zip_size
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rng = random.Random(42)
            files = {}
            for name, data in (("plain.txt", b"x" * 65000),
                               ("qa/rand.bin", bytes(rng.getrandbits(8) for _ in range(65000))),
                               ("qa/empty", b"")):
                payload = root / name.replace("/", "_")
                payload.write_bytes(data)
                files[name] = payload
            measured = measure_windows_members("Release", files)
            for compressed in (False, True):
                archive = root / f"measured-{compressed}.zip"
                write_zip(archive, "Release", files, compress_always=compressed)
                self.assertEqual(archive.stat().st_size,
                                 measured_zip_size("Release", files, measured, "SHA256SUMS.txt", compressed))
    def test_windows_split_deterministic_overlay(self):
        import random
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data = root / "data"
            data.mkdir()
            rng = random.Random(4901)
            files = {}
            # Random payloads force the single-archive cap and QA sharding.
            for index, name in enumerate(("cellseed.exe", "Cellseed-QA.exe", "qa/a.elf", "qa/b.elf", "qa/c.txt")):
                payload = data / str(index)
                payload.write_bytes(bytes(rng.getrandbits(8) for _ in range(1600)))
                files[name] = payload
            a = root / "a"
            b = root / "b"
            a.mkdir()
            b.mkdir()
            cap = 4096
            records = write_windows_archives(a, "Release", files, cap)
            other = write_windows_archives(b, "Release", files, cap)
            self.assertEqual(records, other)
            self.assertGreaterEqual(len(records), 3)
            seen = set()
            payload = set()
            parts = []
            for name, checksum, count in records:
                archive = a / name
                self.assertEqual(digest(archive.read_bytes()), checksum)
                self.assertEqual(archive.read_bytes(), (b / name).read_bytes())
                self.assertLessEqual(archive.stat().st_size, cap)
                with zipfile.ZipFile(archive) as z:
                    names = set(z.namelist())
                    self.assertTrue(all(info.compress_type == zipfile.ZIP_DEFLATED for info in z.infolist()))
                    self.assertFalse(seen.intersection(names))
                    seen.update(names)
                    manifest = next(n.split("/", 1)[1] for n in names if n.startswith("Release/SHA256SUMS"))
                    parts.append((archive, manifest))
                    members = {n.split("/", 1)[1] for n in names if n != "Release/" + manifest}
                    self.assertEqual(len(members), count)
                    payload.update(members)
            self.assertEqual(payload, set(files))
            validate_windows_union(parts, "Release", files, cap)
            with self.assertRaisesRegex(ValueError, "incomplete"):
                validate_windows_union(parts[:-1], "Release", files, cap)
            with self.assertRaisesRegex(ValueError, "collide"):
                validate_windows_union(parts + parts[:1], "Release", files, cap)

    def test_windows_oversized_main_relocates_diagnostics(self):
        import random
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rng = random.Random(6001)
            names = ("cellseed.exe", "CellseedMenu.exe", "inspect_cpu_output.exe",
                     "psl1ght_initial_tls_lwmutex.exe", "qa/owned.elf", "Cellseed-QA.exe")
            files = {}
            for i, name in enumerate(names):
                path = root / str(i)
                path.write_bytes(bytes(rng.getrandbits(8) for _ in range(1200)))
                files[name] = path
            dirs = (root / "a", root / "b")
            for out in dirs:
                out.mkdir()
            cap = 4096
            reports = [write_windows_archives(out, "Release", files, cap) for out in dirs]
            self.assertEqual(*reports)
            seen = set()
            for name, checksum, count in reports[0]:
                archive = dirs[0] / name
                self.assertEqual(digest(archive.read_bytes()), checksum)
                self.assertEqual(archive.read_bytes(), (dirs[1] / name).read_bytes())
                self.assertLessEqual(archive.stat().st_size, cap)
                with zipfile.ZipFile(archive) as z:
                    payload = {n.removeprefix("Release/") for n in z.namelist()
                               if not n.startswith("Release/SHA256SUMS")}
                    self.assertEqual(len(payload), count)
                    self.assertFalse(seen.intersection(payload))
                    seen.update(payload)
                    if name == "Release.zip":
                        self.assertEqual(payload, {"cellseed.exe", "CellseedMenu.exe"})
                    else:
                        self.assertTrue(payload.isdisjoint({"cellseed.exe", "CellseedMenu.exe"}))
            self.assertEqual(seen, set(files))

    def test_windows_essential_main_overflow_refused(self):
        import random
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rng = random.Random(6002)
            files = {}
            for name in ("cellseed.exe", "CellseedMenu.exe", "inspect_cpu_output.exe"):
                path = root / name
                path.write_bytes(bytes(rng.getrandbits(8) for _ in range(2500)))
                files[name] = path
            out = root / "output"
            out.mkdir()
            with self.assertRaisesRegex(ValueError, "predicted archive exceeds cap"):
                write_windows_archives(out, "Release", files, 4096)
            self.assertEqual(list(out.iterdir()), [])

    def test_windows_allowlist_and_headers(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            build = root / "build"
            build.mkdir()
            for d, name in (("docs", "BUILD-061.md"), ("launcher", "README.md")):
                (root / d).mkdir()
                (root / d / name).write_text("docs")
            pe = bytearray(90)
            pe[:2] = b"MZ"
            pe[60:64] = (64).to_bytes(4, "little")
            pe[64:70] = b"PE\0\0\x64\x86"
            pe[88:90] = b"\x0b\x02"
            # Use the actual, fixed project generators rather than a header-only ELF stand-in.
            shutil.copytree(ROOT / "tools", root / "tools", ignore=shutil.ignore_patterns("__pycache__"))
            (root / "tests").mkdir()
            shutil.copyfile(ROOT / "tests/test_spu_dfm_048.py", root / "tests/test_spu_dfm_048.py")
            shutil.copyfile(ROOT / "tests/test_spu_frds_049.py", root / "tests/test_spu_frds_049.py")
            shutil.copyfile(ROOT / "tests/test_spu_dfm_invalid_050.py", root / "tests/test_spu_dfm_invalid_050.py")
            shutil.copyfile(ROOT / "tests/test_spu_frds_canonical_051.py", root / "tests/test_spu_frds_canonical_051.py")
            shutil.copyfile(ROOT / "tests/test_spu_fesd_052.py", root / "tests/test_spu_fesd_052.py")
            for name in ("test_spu_fesd_nan_056.py", "test_spu_fesd_snan_057.py", "test_spu_fesd_negative_qnan_061.py", "test_spu_fesd_negative_canonical_062.py", "test_spu_fesd_negative_snan_063.py"):
                shutil.copyfile(ROOT / "tests" / name, root / "tests" / name)
            shutil.copytree(ROOT / "rsx-draw-seed" / "examples", root / "rsx-draw-seed" / "examples")
            # The authored POINTS fixture additionally reads two fixed shader
            # hex sources; copy just those sources into the isolated repo.
            for shader in ("vp-mov-reference/matrix.hex", "fp-mov-reference/identity.hex"):
                target = root / shader
                target.parent.mkdir(exist_ok=True)
                shutil.copyfile(ROOT / shader, target)
            generate_owned_fixtures(root, build)
            # Snapshot exact owned fixture bytes before tampering or adding test PE stubs.
            # A real independent generator rerun below validates the original snapshot;
            # the first tamper also uses real regeneration. Subsequent independent
            # corruption cases exercise the same production comparison using cached
            # exact regenerated bytes, avoiding thousands of repeated subprocesses.
            golden = Path(tmp) / "golden"
            shutil.copytree(build, golden)
            def replay_golden(root_arg, dest):
                self.assertEqual(root_arg, root)
                shutil.copytree(golden, dest, dirs_exist_ok=True)
            def cached_probe():
                with mock.patch("package_061.generate_owned_fixtures", side_effect=replay_golden) as regeneration:
                    try:
                        return windows_entries(root, build)
                    finally:
                        regeneration.assert_called_once()
            for name in WINDOWS_BUILD_FILES:
                if name.endswith(".exe"):
                    f = build / name
                    f.parent.mkdir(parents=True, exist_ok=True)
                    f.write_bytes(pe)
            (build / "qa/unlisted.exe").write_bytes(pe)
            (build / "qa/unlisted.ppu.elf").write_bytes(b"\x7fELF\x02\x02unlisted")
            result = windows_entries(root, build)
            self.assertEqual(set(result), set(WINDOWS_BUILD_FILES) | {"README.md", "MENU.md"})
            # A syntactically valid plaintext ELF is insufficient; contents must
            # match the project generator, including tampering after its header.
            fixture = build / "qa/point-flip-good.elf"
            correct = fixture.read_bytes()
            fixture.write_bytes(correct[:-1] + bytes([correct[-1] ^ 1]))
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                windows_entries(root, build)
            fixture.write_bytes(correct)
            event = build / "qa/spu-note-legacy.elf"
            correct = event.read_bytes()
            event.write_bytes(correct + b"not our fixture")
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            event.write_bytes(correct)
            flag = build / "qa/lv2-flags-dual-timeout.elf"
            correct = flag.read_bytes()
            flag.write_bytes(correct + b"not our fixture")
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            flag.write_bytes(correct)
            dfm = build / "qa/spu-dfm-vectors-048.txt"
            correct = dfm.read_bytes()
            dfm.write_bytes(bytes([correct[0] ^ 1]) + correct[1:])
            self.assertNotEqual(dfm.read_bytes(), correct)
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            dfm.write_bytes(correct)
            frds = build / "qa/spu-frds-vectors-049.txt"
            correct = frds.read_bytes()
            frds.write_bytes(bytes([correct[0] ^ 1]) + correct[1:])
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            frds.write_bytes(correct)
            nested = build / "qa/lv2-nested-mutex-transfer.elf"
            correct = nested.read_bytes()
            nested.write_bytes(correct + b"not our fixture")
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            nested.write_bytes(correct)
            sibling = build / "qa/lv2-sibling-mutex-transfer.elf"
            correct = sibling.read_bytes()
            sibling.write_bytes(correct + b"not our fixture")
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            sibling.write_bytes(correct)
            invalid = build / "qa/spu-dfm-invalid-vectors-050.txt"
            correct = invalid.read_bytes()
            invalid.write_bytes(bytes([correct[0] ^ 1]) + correct[1:])
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            invalid.write_bytes(correct)
            third = build / "qa/lv2-third-timer-sleep.elf"
            correct = third.read_bytes()
            third.write_bytes(correct + b"not our fixture")
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            third.write_bytes(correct)
            canonical = build / "qa/spu-frds-canonical-vectors-051.txt"
            correct = canonical.read_bytes()
            canonical.write_bytes(bytes([correct[0] ^ 1]) + correct[1:])
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            canonical.write_bytes(correct)
            fourth = build / "qa/lv2-fourth-atomic-set.elf"
            correct = fourth.read_bytes()
            fourth.write_bytes(correct + b"not our fixture")
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            fourth.write_bytes(correct)
            fesd = build / "qa/spu-fesd-vectors-052.txt"
            correct = fesd.read_bytes()
            fesd.write_bytes(bytes([correct[0] ^ 1]) + correct[1:])
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            fesd.write_bytes(correct)
            for text in ("spu-fesd-nan-056-vectors.txt", "spu-fesd-snan-057-vectors.txt", "spu-fesd-negative-qnan-061-vectors.txt", "spu-fesd-negative-canonical-062-vectors.txt", "spu-fesd-negative-snan-063-vectors.txt"):
                f=build / "qa" / text
                correct=f.read_bytes();f.write_bytes(bytes([correct[0] ^ 1])+correct[1:])
                with self.assertRaisesRegex(ValueError, "fixture differs"):
                    cached_probe()
                f.write_bytes(correct)

            for name in ("lv2-wrapper-all-wrapper.elf", "lv2-zombies-orphan-preserve.elf", "lv2-detached-reuse-fresh-reuse.elf", "lv2-detached-pair-pair-exit.elf", "lv2-detached-trio-trio-exit.elf", "lv2-detached-quartet-quartet-exit.elf", "lv2-joinable-wave-wave-normal.elf", "lv2-multi-mutex-alias-deadline.elf", "lv2-semaphore-atomic-timeout.elf", "lv2-semaphore-reuse-stale-join.elf", "lv2-semaphore-detached-both-timeout.elf", "lv2-semaphore-detached-pair-aliased-output.elf", "lv2-semaphore-detached-trio-deadline-before.elf", "lv2-semaphore-poster-joinable-before-third-wait.elf", "lv2-semaphore-poster-second-before-first-reap.elf"):
                f=build / "qa" / name
                correct=f.read_bytes();f.write_bytes(correct+b"not our fixture")
                with self.assertRaisesRegex(ValueError, "fixture differs"):
                    cached_probe()
                f.write_bytes(correct)
            fifth = build / "qa/lv2-fifth-atomic-timeout.elf"
            correct = fifth.read_bytes()
            fifth.write_bytes(correct + b"not our fixture")
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            fifth.write_bytes(correct)
            static_pair = build / "qa/static-pair-input-color.bin"
            correct = static_pair.read_bytes()
            static_pair.write_bytes(bytes([correct[0] ^ 1]) + correct[1:])
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            static_pair.write_bytes(correct)
            demo = build / "synthetic-fifo.bin"
            correct = demo.read_bytes()
            demo.write_bytes(correct + b"other capture")
            with self.assertRaisesRegex(ValueError, "fixture differs"):
                cached_probe()
            demo.write_bytes(correct)
            f = build / "qa/gcm_first_segment_observer.exe"
            f.write_bytes(b"not executable")
            with self.assertRaises(ValueError):
                windows_entries(root, build)
            f.unlink()
            with self.assertRaises(ValueError):
                windows_entries(root, build)


if __name__ == "__main__":
    unittest.main()
