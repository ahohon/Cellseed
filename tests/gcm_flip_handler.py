"""Generate owned synthetic flip-handler cases without external ELF mutation."""
from pathlib import Path
import subprocess
import sys
import tempfile
root=Path(__file__).resolve().parents[1]
exe=Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as d:
    paths=[]
    for mode in ("valid","preinit","unaligned","unmapped","wide","nonexec","entry-misaligned","entry-trap","toc-wrong","toc-unaligned","toc-unmapped","toc-executable"):
        out=Path(d)/(mode+".elf")
        subprocess.run([sys.executable,str(root/"tools/make_gcm_flip_handler_fixture.py"),str(out),"--mode",mode],check=True)
        paths.append(str(out))
    subprocess.run([exe,*paths],check=True)
