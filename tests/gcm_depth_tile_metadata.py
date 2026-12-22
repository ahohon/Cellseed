"""Generate owned synthetic depth-tile-metadata cases without external ELF mutation."""
from pathlib import Path
import subprocess
import sys
import tempfile
root=Path(__file__).resolve().parents[1]
exe=Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as d:
    paths=[]
    for mode in ("valid","comp7","comp8","comp10","comp11","comp12","main","range","wide"):
        out=Path(d)/(mode+".elf")
        subprocess.run([sys.executable,str(root/"tools/make_gcm_depth_tile_metadata_fixture.py"),str(out),"--mode",mode],check=True)
        paths.append(str(out))
    subprocess.run([exe,*paths],check=True)
