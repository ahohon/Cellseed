#!/usr/bin/env python3
"""Read-only pre-publication audit for a Cellseed source ZIP."""
import argparse
import hashlib
from pathlib import PurePosixPath
import re
import zipfile

OLD_WRAPPER = re.compile(r"(?:build_|package_|test_package_|qa_)(\d{3})\.(?:py|cpp)$")
FORBIDDEN_SUFFIX = {".elf", ".exe", ".dll", ".so", ".o", ".d", ".zip",
                    ".iso", ".self", ".sprx", ".rgba", ".depth", ".spv",
                    ".png", ".log", ".key", ".pem", ".pfx", ".pyc"}
FORBIDDEN_DIR = {"__pycache__", ".git", ".aws", ".codex", ".agents"}
def audit(path, release):
    errors = []
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        if len(set(names)) != len(names):
            errors.append("duplicate paths")
        contents = {}
        for n in names:
            p = PurePosixPath(n)
            if p.is_absolute() or ".." in p.parts or not p.parts or p.parts[0] != "Cellseed":
                errors.append(f"invalid source path: {n}"); continue
            if n.endswith("/"):
                continue
            rel = "/".join(p.parts[1:])
            b = z.read(n)
            contents[rel] = b
            if p.suffix.lower() in FORBIDDEN_SUFFIX or FORBIDDEN_DIR.intersection(p.parts):
                errors.append(f"generated/private file: {rel}")
            if b.startswith((b"\x7fELF", b"MZ", b"PK\x03\x04")):
                errors.append(f"binary archive/executable: {rel}")
            if len(p.parts) == 3 and p.parts[1] == "tools":
                m = OLD_WRAPPER.fullmatch(p.name)
                if m and int(m[1]) != release:
                    errors.append(f"obsolete release entrypoint: {rel}")
            if rel != "tools/repository_hygiene.py":
                if any(x in b for x in (b"/workspace/" + b"scratch/", b"ccarenv_" + b"b64_",
                                       b"libfile_" + b"fde3_", b"-----BEGIN " + b"PRIVATE KEY-----")):
                    errors.append(f"private path or key marker: {rel}")
        manifest = contents.pop("SHA256SUMS.txt", None)
        if manifest is None:
            errors.append("missing SHA256SUMS.txt")
        else:
            listed = {}
            for line in manifest.decode("utf-8").splitlines():
                h, sep, n = line.partition("  ")
                if not sep or n in listed or not re.fullmatch(r"[a-f0-9]{64}",h):
                    errors.append("invalid manifest record"); continue
                listed[n] = h
            if set(listed) != set(contents):
                errors.append("manifest path set differs")
            for n,b in contents.items():
                if listed.get(n) != hashlib.sha256(b).hexdigest():
                    errors.append(f"manifest mismatch: {n}")
        if z.testzip() is not None:
            errors.append("ZIP CRC failure")
    if errors:
        raise SystemExit("\n".join(errors))
    print(f"PASS: {len(contents)} source payloads, current release {release:03d}, manifest and CRC verified")

if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive")
    p.add_argument("--release",type=int,required=True)
    a=p.parse_args()
    audit(a.archive,a.release)
