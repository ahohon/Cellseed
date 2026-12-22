"""Build only the canonical two-packet test prefix, not a .vpo loader."""
from pathlib import Path
import struct
import sys
def prefix(raw):
    if not (16 <= len(raw) <= 128 and len(raw) % 16 == 0):
        raise ValueError("one to eight complete instructions required")
    return struct.pack(">4I", 0x81e9c, 0, 0, ((len(raw)//4) << 18) | 0xb80) + raw
if __name__ == "__main__":
    src, dst = map(Path, sys.argv[1:])
    dst.write_bytes(prefix(bytes.fromhex(src.read_text())))
