"""Resolve a build-produced program path supplied to an owned test harness."""
from pathlib import Path


def resolve_program(arg):
    path = Path(arg)
    # MinGW links "program.exe" even if Makefile supplies "program" to
    # Python. Prefer the exact path when it exists; never search PATH.
    if not path.exists() and not path.suffix:
        candidate = path.with_suffix(".exe")
        if candidate.is_file():
            path = candidate
    return path.resolve(strict=True)
