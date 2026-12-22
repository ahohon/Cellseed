"""Public CLI golden test for software coverage only."""
from pathlib import Path
import subprocess
import sys

binary = Path(sys.argv[1]).resolve()
p = subprocess.run([binary], check=True, capture_output=True, text=True)
assert p.stdout == (
    "SYNTHETIC SOFTWARE COVERAGE, NOT GPU OR GAMEPLAY\n"
    "......\n"
    ".###..\n"
    ".##...\n"
    ".#....\n"
    "......\n"
    "......\n"
    "candidates=16 covered=6\n"
), p.stdout
print("RasterSeed CLI: exact 6x6 coverage pattern")
