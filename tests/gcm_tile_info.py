"""Generate owned synthetic tile-info cases without external ELF mutation."""
from pathlib import Path
import subprocess
import sys
import tempfile
root=Path(__file__).resolve().parents[1]
exe=Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as d:
    paths=[]
    for mode in ("valid","preinit","wide","main","comp","zero-size","zero-pitch","unsupported-pitch","range","wide-location","wide-offset","wide-size","wide-pitch","wide-comp","wide-base","wide-bank","overflow-range"):
        out=Path(d)/(mode+".elf")
        subprocess.run([sys.executable,str(root/"tools/make_gcm_tile_info_fixture.py"),str(out),"--mode",mode],check=True)
        paths.append(str(out))
    subprocess.run([exe,*paths],check=True)
