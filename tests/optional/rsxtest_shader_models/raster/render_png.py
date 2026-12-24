"""Lossless RGB buffer PNG only: no overlays, no invented pixels."""
from PIL import Image
from pathlib import Path
import sys,hashlib
raw=Path(sys.argv[1]).read_bytes()
assert len(raw)==1280*720*3
p=Path(sys.argv[2])
Image.frombytes('RGB',(1280,720),raw).save(p,compress_level=9)
with Image.open(p) as result: assert result.mode=='RGB' and result.size==(1280,720) and result.tobytes()==raw
print("exact PNG RGB",hashlib.sha256(raw).hexdigest(),hashlib.sha256(p.read_bytes()).hexdigest(),p.stat().st_size)
