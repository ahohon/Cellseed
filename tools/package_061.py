#!/usr/bin/env python3
"""Deterministic Cellseed 0.61 source and optional Windows x64 release ZIPs."""
import argparse
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path
import zipfile
import zlib
from build_061 import QA_CORE_TESTS, QA_MENU_TESTS, QA_FIXTURES, QA_OBSERVERS, QA_RENDER_TESTS

ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.61"
SOURCE_ROOTS = (
    ".github", "bridge-seed", "combined-pass-reference", "depth-reference", "docs", "examples",
    "fp-mov-reference", "include", "launcher", "raster-seed", "reference-workload", "rsx-draw-seed",
    "rsx-matrix-draw-reference", "rsx-static1-capture-reference", "rsxseed", "src", "tests", "texture-reference", "textured-triangle-reference", "tools",
    "vp-mov-reference", "vp-stream-reference", "vulkan-seed", "windows-seed",
)
SOURCE_TOP = (".gitignore", "Makefile", "README.md", "README.ru.md", "CHANGELOG.md")
SOURCE_SUFFIXES = {".py", ".cpp", ".md", ".hpp", ".hex", ".vcg", ".s", ".fcg", ".c", ".json", ".ld", ".yml", ".yaml", ".frag", ".vert", ".patch", ".h", ".inc", ".comp", ".csv", ".sh"}
# Retain documented, versioned benchmark text only; other .txt may be logs.
SOURCE_TEXT = {"docs/perf/gprof-compute.txt", "docs/perf/gprof-memory.txt", "tests/optional/rsxtest_shader_models/font/WITNESS-SHA256.txt"}
SOURCE_NAMES = {"Makefile", ".gitignore", "CMakeLists.txt", "LICENSE", "COPYING"}
EXCLUDE_DIRS = {"__pycache__", ".out", ".git", ".agents", ".codex", ".aws", "fixtures", "qa-logs", "logs", "artifacts", "output", "out", "dist", "tmp", "temp", "node_modules", "__pypackages__"}
WINDOWS_BUILD_FILES = (
    "cellseed.exe", "CellseedMenu.exe", "Cellseed-QA.exe", "rsx-draw.exe", "inspect_cpu_output.exe",
    "inspect_public_spu_mpyhhau_075.exe", "inspect_public_spu_ahi_076.exe", "inspect_public_spu_bare_decimal_077.exe", "inspect_public_spu_sfhi_078.exe", "inspect_public_semaphore_detached_final.exe", "inspect_public_semaphore_poster_overflow.exe", "psl1ght_mmapper_map.exe", "psl1ght_mapped_lwmutex.exe", "psl1ght_rsxtimestamp_ramfs.exe", "psl1ght_rsxtimestamp_chmod.exe", "psl1ght_mapped_lwmutex_lock.exe", "psl1ght_initial_tls_lwmutex.exe",
    "inspect_public_spu_orx_079.exe", "inspect_public_spu_nand_080.exe", "inspect_public_spu_eqv_081.exe", "inspect_public_spu_andhi_082.exe", "inspect_public_spu_orhi_083.exe",
    "synthetic-fifo.bin", "synthetic-positions.bin", "primitives_draw_prefix.exe", "primitives_experimental_prefix.exe", "inspect_public_pair_sync.exe", "inspect_public_nested_sync.exe", "inspect_public_sibling_sync.exe", "inspect_public_third_sibling_sync.exe", "inspect_public_fourth_sibling_sync.exe", "inspect_public_spu_fpu_host_052.exe", "inspect_public_fifth_sibling_sync.exe", "inspect_public_stwx_055.exe", "inspect_public_spu_printf_event_053.exe", "inspect_public_spu_printf_events_054.exe", "inspect_public_thread_exit_wrap.exe", "inspect_public_zombie_master.exe", "inspect_public_spu_fesd_nan_056.exe", "inspect_public_spu_fesd_snan_057.exe", "static1_guest_trace.exe", "static1_process_params.exe", "inspect_public_spu_printf_sink_058.exe", "inspect_public_detached_reuse.exe", "inspect_public_detached_pair.exe", "inspect_public_detached_trio.exe", "inspect_public_spu_addx_059.exe", "inspect_public_spu_addx_carry_060.exe", "inspect_public_detached_quartet.exe", "inspect_public_spu_fesd_negative_qnan_061.exe", "inspect_public_spu_fesd_negative_canonical_062.exe", "inspect_public_joinable_wave.exe", "inspect_public_multi_mutex.exe", "inspect_public_spu_fesd_negative_snan_063.exe", "inspect_public_spu_printf_sink_064.exe", "inspect_public_spu_printf_drain_065.exe", "inspect_public_spu_sfh_066.exe", "inspect_public_spu_sfx_067.exe", "inspect_public_spu_sfx_068.exe", "inspect_public_semaphore.exe", "inspect_public_semaphore_reuse.exe", "inspect_public_semaphore_detached.exe", "static1_live_fifo_validation.exe", "inspect_public_spu_printf_drain_069.exe", "inspect_public_spu_mpys_070.exe", "inspect_public_spu_mpyhh_071.exe", "inspect_public_semaphore_detached_pair.exe", "inspect_public_semaphore_detached_trio.exe", "psl1ght_sparse_public.exe", "psl1ght_spinlock_init.exe", "psl1ght_mmapper_reserve.exe", "psl1ght_spinlock_lock.exe", "inspect_public_spu_mpyhha_072.exe", "inspect_public_spu_printf_drain_073.exe", "inspect_public_spu_mpyhhu_074.exe", "inspect_public_semaphore_poster_joinable.exe", "inspect_public_semaphore_poster_second.exe", "psl1ght_spinlock_unlock.exe", "psl1ght_initial_tls.exe", "psl1ght_mmapper_object.exe",
) + tuple("qa/" + name + ".exe" for name in QA_CORE_TESTS + QA_MENU_TESTS + QA_RENDER_TESTS) + tuple("qa/" + name for _, name, _ in QA_FIXTURES) + tuple("qa/" + name + ".exe" for name, _ in QA_OBSERVERS)


def real_file(p):
    return p.is_file() and not p.is_symlink()


def source_entries(root):
    result = {}
    def add(p):
        if not real_file(p):
            raise ValueError(f"not a regular source file: {p}")
        n = p.relative_to(root).as_posix()
        if n in result:
            raise ValueError(f"duplicate source path: {n}")
        result[n] = p
    for n in SOURCE_TOP:
        add(root / n)
    for sub in SOURCE_ROOTS:
        folder = root / sub
        if folder.is_symlink() or not folder.is_dir():
            raise ValueError(f"missing or linked source directory: {folder}")
        for here, dirs, names in os.walk(folder, followlinks=False):
            path = Path(here)
            dirs[:] = sorted(n for n in dirs if not n.lower().startswith(("build", "fixtures", "qa-logs"))
                             and not n.startswith(".") and n not in EXCLUDE_DIRS and not (path / n).is_symlink())
            for name in sorted(names):
                f = path / name
                rel = f.relative_to(root).as_posix()
                if f.is_symlink():
                    raise ValueError(f"linked source file: {f}")
                if (f.suffix.lower() in SOURCE_SUFFIXES or name in SOURCE_NAMES or rel in SOURCE_TEXT):
                    # Even a whitelisted .py/.hex/etc must not be a binary ELF/SELF/PE archive.
                    with f.open("rb") as inp:
                        if inp.read(4).startswith((b"\x7fELF", b"SCE\x00", b"MZ", b"PK\x03\x04")):
                            raise ValueError(f"binary masquerading as source: {f}")
                    add(f)
    return result


def generate_owned_fixtures(root, dest):
    """Regenerate the allowlisted original guest fixtures in an isolated directory."""
    qa = dest / "qa"
    qa.mkdir(parents=True, exist_ok=True)
    for generator, name, extra in QA_FIXTURES:
        script = root / "tools" / generator
        if not real_file(script) or script.parent.is_symlink():
            raise ValueError(f"missing or linked fixture generator: {generator}")
        subprocess.run([sys.executable, "-B", str(script), str(qa / name), *extra], cwd=root, check=True)
    demo = root / "rsx-draw-seed/examples/make_fixture.py"
    if not real_file(demo) or demo.parent.is_symlink() or demo.parent.parent.is_symlink():
        raise ValueError("missing or linked RSX demo fixture generator")
    subprocess.run([sys.executable, "-B", str(demo), str(dest / "synthetic-fifo.bin"),
                    str(dest / "synthetic-positions.bin")], cwd=root, check=True)


def verify_owned_fixtures(root, files):
    with tempfile.TemporaryDirectory(prefix="cellseed-061-fixtures-") as temporary:
        regenerated = Path(temporary)
        generate_owned_fixtures(root, regenerated)
        names = ["qa/" + name for _, name, _ in QA_FIXTURES]
        names += ["synthetic-fifo.bin", "synthetic-positions.bin"]
        for name in names:
            if not real_file(regenerated / name) or (regenerated / name).read_bytes() != files[name].read_bytes():
                raise ValueError(f"fixture differs from the original project generator: {name}")


def windows_entries(root, build):
    files = {name: build / name for name in WINDOWS_BUILD_FILES}
    files.update({"README.md": root / "docs/BUILD-061.md", "MENU.md": root / "launcher/README.md"})
    for name, f in files.items():
        if not real_file(f) or any(p.is_symlink() for p in (f.parent,)):
            raise ValueError(f"missing or linked Windows release input: {name}")
        with f.open("rb") as inp:
            header = inp.read(64)
            if name.endswith(".exe"):
                if len(header) < 64 or header[:2] != b"MZ":
                    raise ValueError(f"not PE: {name}")
                offset = int.from_bytes(header[60:64], "little")
                inp.seek(offset)
                pe = inp.read(26)
                if pe[:4] != b"PE\0\0" or pe[4:6] != b"\x64\x86" or pe[24:26] != b"\x0b\x02":
                    raise ValueError(f"not Windows x64 PE32+: {name}")
            elif name.endswith(".elf"):
                # Explicit owned SPU note fixtures use ELF32 BE; all older PPU fixtures stay ELF64 BE.
                elf32_names = {"qa/" + n for g, n, _ in QA_FIXTURES if g == "make_spu_legacy_note_fixture_046.py"}
                expected = b"\x7fELF\x01\x02" if name in elf32_names else b"\x7fELF\x02\x02"
                if not header.startswith(expected):
                    raise ValueError(f"not expected plaintext ELF class/data: {name}")
    verify_owned_fixtures(root, files)
    return files


def digest(data):
    return hashlib.sha256(data).hexdigest()


# Direct-upload cap for the user's current Windows/ChatGPT delivery.
ARCHIVE_LIMIT = 20 * 1024 * 1024


class ArchiveTooLarge(ValueError):
    pass


def write_zip(path, prefix, files, max_bytes=None, manifest_name="SHA256SUMS.txt", compress_always=False):
    if manifest_name in files:
        raise ValueError(f"manifest collides with input: {manifest_name}")
    # Read a single snapshot, build internal SHA manifest from those bytes,
    # and choose a deterministic ZIP method before writing the new archive.
    entries = [(name, files[name].read_bytes()) for name in sorted(files)]
    manifest = "".join(digest(data) + "  " + name + "\n" for name, data in entries).encode("utf-8")
    entries.append((manifest_name, manifest))
    # ZIP32 STORED: local header 30 + central header 46 + twice filename,
    # payload, and EOCD 22. Fixed ZipInfo metadata has no extra fields.
    stored_size = 22 + sum(76 + 2 * len((prefix + "/" + name).encode("utf-8")) + len(data)
                           for name, data in entries)
    method = zipfile.ZIP_DEFLATED if compress_always or (max_bytes is not None and stored_size > max_bytes) else zipfile.ZIP_STORED
    with path.open("xb") as stream, zipfile.ZipFile(stream, "w") as z:
        for name, data in entries:
            info = zipfile.ZipInfo(prefix + "/" + name, (2020, 1, 1, 0, 0, 0))
            info.create_system = 3
            perms = 0o755 if name.endswith(".sh") else 0o644
            info.external_attr = (0o100000 | perms) << 16
            z.writestr(info, data, compress_type=method,
                       compresslevel=9 if method == zipfile.ZIP_DEFLATED else None)
    with zipfile.ZipFile(path) as z:
        if z.testzip() is not None:
            raise ValueError(f"CRC mismatch: {path}")
        expected = [prefix + "/" + name for name, _ in entries]
        if z.namelist() != expected:
            raise ValueError(f"archive members mismatch: {path}")
        for name, data in entries:
            if digest(z.read(prefix + "/" + name)) != digest(data):
                raise ValueError(f"archive SHA mismatch: {name}")
    if max_bytes is not None and path.stat().st_size > max_bytes:
        raise ArchiveTooLarge(f"archive exceeds {max_bytes} bytes even after compression: {path}")
    return digest(path.read_bytes())



def validate_windows_union(parts, prefix, files, max_bytes):
    """Independently verify all archive content hashes and a collision-free exact union."""
    seen_names = set()
    seen_payload = {}
    for path, manifest_name in parts:
        if path.stat().st_size > max_bytes:
            raise ArchiveTooLarge(f"archive exceeds {max_bytes} bytes: {path}")
        with zipfile.ZipFile(path) as z:
            names = z.namelist()
            if len(names) != len(set(names)) or seen_names.intersection(names):
                raise ValueError("archive overlay paths collide")
            if z.testzip() is not None or any(not n.startswith(prefix + "/") for n in names):
                raise ValueError("archive CRC or prefix mismatch")
            seen_names.update(names)
            manifest_path = prefix + "/" + manifest_name
            lines = z.read(manifest_path).decode("utf-8").splitlines()
            expected_names = []
            for line in lines:
                checksum, rel = line.split("  ", 1)
                if rel in seen_payload or rel not in files:
                    raise ValueError(f"unexpected or duplicate archive payload: {rel}")
                data = z.read(prefix + "/" + rel)
                if checksum != digest(data) or checksum != digest(files[rel].read_bytes()):
                    raise ValueError(f"archive/manifest payload mismatch: {rel}")
                seen_payload[rel] = checksum
                expected_names.append(prefix + "/" + rel)
            if set(names) != set(expected_names) | {manifest_path}:
                raise ValueError("unexpected archive member outside manifest")
    if set(seen_payload) != set(files):
        raise ValueError("archive union incomplete")


def deflate_length(data):
    """Match zipfile's fixed level-9 raw DEFLATE, without writing trial archives."""
    compressor = zlib.compressobj(9, zlib.DEFLATED, -15)
    return len(compressor.compress(data)) + len(compressor.flush())


def measure_windows_members(prefix, files):
    # A single measurement pass. The actual archive writer still snapshots,
    # compresses, validates CRC/SHA, checks caps and validates the union.
    measured = {}
    for name in sorted(files):
        data = files[name].read_bytes()
        header = 76 + 2 * len((prefix + "/" + name).encode("utf-8"))
        line = (digest(data) + "  " + name + "\n").encode("utf-8")
        measured[name] = (header, len(data), deflate_length(data), line)
    return measured


def measured_zip_size(prefix, names, measured, manifest_name, compressed):
    # Exact ZIP32 headers, EOCD, and raw DEFLATE lengths (including separately
    # compressed manifest). All inputs are restricted by the small archive cap.
    manifest = b"".join(measured[name][3] for name in sorted(names))
    header = 76 + 2 * len((prefix + "/" + manifest_name).encode("utf-8"))
    which = 2 if compressed else 1
    return (22 + sum(measured[n][0] + measured[n][which] for n in names)
            + header + (deflate_length(manifest) if compressed else len(manifest)))


def write_windows_archives(out, prefix, files, max_bytes=ARCHIVE_LIMIT):
    """Prefer one archive, else deterministic main + first-fit QA overlays."""
    parts, records = [], []
    measured = measure_windows_members(prefix, files)

    def estimate(names, manifest, compressed=True):
        return measured_zip_size(prefix, names, measured, manifest, compressed)

    with tempfile.TemporaryDirectory(prefix="cellseed-061-zip-", dir=out) as temporary:
        temp = Path(temporary)

        def emit(stem, subset, manifest_name, compressed=False):
            if not subset:
                raise ValueError("empty Windows archive subset")
            predicted = estimate(subset, manifest_name, compressed)
            if predicted > max_bytes:
                raise ArchiveTooLarge(f"predicted archive exceeds cap: {stem}")
            name = stem + ".zip"
            candidate = temp / name
            checksum = write_zip(candidate, prefix, subset, max_bytes=max_bytes,
                                 manifest_name=manifest_name, compress_always=compressed)
            # Mismatch is a hard failure, never chunk a possibly changed payload.
            if candidate.stat().st_size != predicted:
                raise ValueError(f"archive measurement mismatch: {name}")
            final = out / name
            if final.exists():
                raise FileExistsError(final)
            candidate.rename(final)
            parts.append((final, manifest_name))
            records.append((name, checksum, len(subset)))

        if estimate(files, "SHA256SUMS.txt", False) <= max_bytes:
            emit(prefix, files, "SHA256SUMS.txt")
        elif estimate(files, "SHA256SUMS.txt") <= max_bytes:
            emit(prefix, files, "SHA256SUMS.txt", compressed=True)
        else:
            qa = {n: p for n, p in files.items() if n.startswith("qa/") or n == "Cellseed-QA.exe"}
            main = {n: p for n, p in files.items() if n not in qa}
            if estimate(main, "SHA256SUMS.txt") > max_bytes:
                # Growing standalone observers can exceed the direct-upload cap.
                # Retain the launcher/runtime/demo/docs in the main archive;
                # optional observers keep their original root paths in overlays.
                essential_names = {"cellseed.exe", "CellseedMenu.exe", "rsx-draw.exe",
                                   "synthetic-fifo.bin", "synthetic-positions.bin", "README.md", "MENU.md"}
                optional = {n: p for n, p in main.items()
                            if n not in essential_names}
                main = {n: p for n, p in main.items() if n in essential_names}
                qa.update(optional)
            emit(prefix, main, "SHA256SUMS.txt", compressed=True)
            if estimate(qa, "SHA256SUMS-QA.txt") <= max_bytes:
                emit(prefix + "-QA", qa, "SHA256SUMS-QA.txt", compressed=True)
            else:
                # Deterministic first-fit decreasing compressed member cost;
                # ties use the path. Calculate exact small manifest per candidate.
                shards = []
                for n in sorted(qa, key=lambda x: (-(measured[x][0] + measured[x][2]), x)):
                    for index, names in enumerate(shards, 1):
                        manifest = f"SHA256SUMS-QA-{index:02d}.txt"
                        if estimate(names + [n], manifest) <= max_bytes:
                            names.append(n)
                            break
                    else:
                        index = len(shards) + 1
                        manifest = f"SHA256SUMS-QA-{index:02d}.txt"
                        if estimate([n], manifest) > max_bytes:
                            raise ArchiveTooLarge(f"single QA payload exceeds cap: {n}")
                        shards.append([n])
                for index, names in enumerate(shards, 1):
                    tag = f"QA-{index:02d}"
                    emit(prefix + "-" + tag, {n: qa[n] for n in names},
                         f"SHA256SUMS-{tag}.txt", compressed=True)
    validate_windows_union(parts, prefix, files, max_bytes)
    return records


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", type=Path, required=True, help="new release directory; must not exist")
    p.add_argument("--windows-build", type=Path, help="explicit directory built by build_061.py --menu --qa")
    args = p.parse_args()
    root = ROOT
    source = source_entries(root)
    windows = windows_entries(root, args.windows_build.resolve()) if args.windows_build else None
    out = args.out.resolve()
    # Prevent release ZIPs entering the source tree and prohibit ambiguous reuse.
    if out == root or root in out.parents:
        p.error("--out must be outside source tree")
    out.mkdir(parents=True, exist_ok=False)
    records = []
    name = f"Cellseed-{VERSION}-source.zip"
    checksum = write_zip(out / name, "Cellseed", source, max_bytes=ARCHIVE_LIMIT)
    records.append(checksum + "  " + name + "\n")
    print(f"{name}: {len(source)} files, SHA256 {checksum}")
    if windows is not None:
        for name, checksum, count in write_windows_archives(out, f"Cellseed-{VERSION}-Windows-x64", windows):
            records.append(checksum + "  " + name + "\n")
            print(f"{name}: {count} files, SHA256 {checksum}")
    with (out / "SHA256SUMS.txt").open("x", encoding="utf-8", newline="\n") as manifest:
        manifest.writelines(records)


if __name__ == "__main__":
    main()
