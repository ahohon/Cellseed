"""Generate two independent synthetic command/data snapshots. No console data."""
import argparse
from pathlib import Path
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("fifo", type=Path)
parser.add_argument("vertex_memory", type=Path)
parser.add_argument("--scissor", type=int, nargs=4, metavar=("X","Y","WIDTH","HEIGHT"),
                    help="emit PSL1GHT-compatible scissor words (unsigned 16-bit fields)")
args = parser.parse_args()
if args.scissor is not None and not all(0 <= field <= 65535 for field in args.scissor):
    parser.error("--scissor needs four values in [0,65535]")
stream = (
    0x00041740, 0x00001042,  # attr 0, stride 16, four F32
    0x00041680, 0x00000000,  # attr 0, local offset 0
    0x400C1714, 0, 0, 0,     # non-incrementing cache invalidation (SDK sequence)
    0x00041808, 5,           # begin triangle list
    0x00041814, 0x02000000,  # indices 0..2
    0x00041808, 0,           # end
)
if args.scissor is not None:
    x,y,width,height = args.scissor
    stream = (0x000808c0, (width << 16) | x, (height << 16) | y) + stream
with args.fifo.open("xb") as f:
    f.write(struct.pack(f">{len(stream)}I", *stream))
with args.vertex_memory.open("xb") as f:
    for x, y in ((-1, 1), (1, 1), (-1, -1)):
        f.write(struct.pack(">ffff", x, y, 0, 1))
