#!/usr/bin/env python3
"""Deterministic Cellseed 0.48 source and optional Windows x64 release ZIPs."""
import argparse
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path
import zipfile
from build_048 import QA_CORE_TESTS, QA_MENU_TESTS, QA_FIXTURES, QA_OBSERVERS, QA_RENDER_TESTS

ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.48"
SOURCE_ROOTS = (
    ".github", "bridge-seed", "combined-pass-reference", "depth-reference", "docs", "examples",
    "fp-mov-reference", "include", "launcher", "raster-seed", "reference-workload", "rsx-draw-seed",
    "rsx-matrix-draw-reference", "rsxseed", "src", "tests", "texture-reference", "textured-triangle-reference", "tools",
    "vp-mov-reference", "vp-stream-reference", "vulkan-seed", "windows-seed",
)
SOURCE_TOP = (".gitignore", "Makefile", "README.md", "README.ru.md", "CHANGELOG.md")
SOURCE_SUFFIXES = {".py", ".cpp", ".md", ".hpp", ".hex", ".vcg", ".s", ".fcg", ".c", ".json", ".ld", ".yml", ".yaml", ".frag", ".vert", ".patch", ".h", ".inc", ".comp", ".csv", ".sh"}
# Retain documented, versioned benchmark text only; other .txt may be logs.
SOURCE_TEXT = {"docs/perf/gprof-compute.txt", "docs/perf/gprof-memory.txt"}
SOURCE_NAMES = {"Makefile", ".gitignore", "CMakeLists.txt", "LICENSE", "COPYING"}
EXCLUDE_DIRS = {"__pycache__", ".out", ".git", ".agents", ".codex", ".aws", "fixtures", "qa-logs", "logs", "artifacts", "output", "out", "dist", "tmp", "temp", "node_modules", "__pypackages__"}
WINDOWS_BUILD_FILES = (
    "cellseed.exe", "CellseedMenu.exe", "Cellseed-QA.exe", "rsx-draw.exe", "inspect_cpu_output.exe",
    "synthetic-fifo.bin", "synthetic-positions.bin", "primitives_draw_prefix.exe", "inspect_public_pair_sync.exe",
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
    with tempfile.TemporaryDirectory(prefix="cellseed-048-fixtures-") as temporary:
        regenerated = Path(temporary)
        generate_owned_fixtures(root, regenerated)
        names = ["qa/" + name for _, name, _ in QA_FIXTURES]
        names += ["synthetic-fifo.bin", "synthetic-positions.bin"]
        for name in names:
            if not real_file(regenerated / name) or (regenerated / name).read_bytes() != files[name].read_bytes():
                raise ValueError(f"fixture differs from the original project generator: {name}")


def windows_entries(root, build):
    files = {name: build / name for name in WINDOWS_BUILD_FILES}
    files.update({"README.md": root / "docs/BUILD-048.md", "MENU.md": root / "launcher/README.md"})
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


def write_zip(path, prefix, files, max_bytes=None):
    # Read a single snapshot, build internal SHA manifest from those bytes,
    # and choose a deterministic ZIP method before writing the new archive.
    entries = [(name, files[name].read_bytes()) for name in sorted(files)]
    manifest = "".join(digest(data) + "  " + name + "\n" for name, data in entries).encode("utf-8")
    entries.append(("SHA256SUMS.txt", manifest))
    # ZIP32 STORED: local header 30 + central header 46 + twice filename,
    # payload, and EOCD 22. Fixed ZipInfo metadata has no extra fields.
    stored_size = 22 + sum(76 + 2 * len((prefix + "/" + name).encode("utf-8")) + len(data)
                           for name, data in entries)
    method = zipfile.ZIP_DEFLATED if max_bytes is not None and stored_size > max_bytes else zipfile.ZIP_STORED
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
        raise ValueError(f"archive exceeds {max_bytes} bytes even after compression: {path}")
    return digest(path.read_bytes())


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", type=Path, required=True, help="new release directory; must not exist")
    p.add_argument("--windows-build", type=Path, help="explicit directory built by build_048.py --menu --qa")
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
    for prefix, members in ((f"Cellseed-{VERSION}-source", source), (f"Cellseed-{VERSION}-Windows-x64", windows)):
        if members is not None:
            name = prefix + ".zip"
            checksum = write_zip(out / name, "Cellseed" if members is source else prefix, members,
                                 max_bytes=ARCHIVE_LIMIT)
            records.append(checksum + "  " + name + "\n")
            print(f"{name}: {len(members)} files, SHA256 {checksum}")
    with (out / "SHA256SUMS.txt").open("x", encoding="utf-8", newline="\n") as manifest:
        manifest.writelines(records)


if __name__ == "__main__":
    main()
