"""Generate a SYNTHETIC RSXSeed fixture, not PS3 console or game output."""
import argparse
from pathlib import Path
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
args = parser.parse_args()
words = (0x00081D90, 0xFF2765B1, 0x000000F0, 0x00040100, 0x00000000,
         0x00040050, 0x1234ABCD)
with args.output.open("xb") as file:
    file.write(struct.pack(f">{len(words)}I", *words))
