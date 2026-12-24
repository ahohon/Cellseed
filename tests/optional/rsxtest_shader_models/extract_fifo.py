"""Extract and pin the authentic original second FIFO from an observer trace."""
from pathlib import Path
import hashlib
import re
import struct
import sys

log = Path(sys.argv[1]).read_text()
assert "NATURAL all mesh snapshots preserved across genuine second PUT refusal; no render" in log
assert "LBZX reuse natural next stop=model-limit retired=5212039 imports=153 pc=1afb8 opcode=913f0000 PUT=1cec GET=1030" in log
assert "RSX reject io=10bc method=368 value=1d01" in log
words = re.findall(r"^FIFO_WORD ([0-9a-f]+) ([0-9a-f]+)$", log, re.M)
assert [int(a, 16) for a, _ in words] == list(range(0x1030, 0x1cec, 4))
raw = b"".join(struct.pack(">I", int(w, 16)) for _, w in words)
assert len(raw) == 3260
assert hashlib.sha256(raw).hexdigest() == "af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693"
Path(sys.argv[2]).write_bytes(raw)
print("Pinned authentic original FIFO: 815 BE words, one idle publication only; no render.")
