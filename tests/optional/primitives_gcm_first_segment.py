#!/usr/bin/env python3
"""Verify immutable public primitives ELF and natural execution in both profiles."""
import hashlib
from pathlib import Path
import subprocess
import sys

EXPECTED="ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b"
def main():
    if len(sys.argv)!=4:
        raise SystemExit("usage: primitives_gcm_first_segment.py CELLSEED OBSERVER PRIMITIVES_ELF")
    app,observer,elf=(Path(x).resolve() for x in sys.argv[1:])
    data=elf.read_bytes()
    if len(data)!=196632 or hashlib.sha256(data).hexdigest()!=EXPECTED:
        raise SystemExit("wrong primitives fixture (expected pinned ps3autotests revision)")
    print("verified public primitives SHA-256",EXPECTED,flush=True)
    for profile,mode,nid in (
        ("--lv2-cell-page","--primitives-legacy","cellGcmSys:0x15bae46b"),
        ("--lv2-cell-page-gcm-first-segment","--primitives-first","cellSysutil:0x887572d5"),
    ):
        result=subprocess.run([str(app),profile,str(elf),"12000"],capture_output=True,text=True,check=False)
        print(result.stdout,end="",flush=True)
        assert result.returncode==1 and not result.stderr
        assert f"prx.unhandled={nid}\n" in result.stdout
        subprocess.run([str(observer),str(elf),mode],check=True)
    assert hashlib.sha256(elf.read_bytes()).hexdigest()==EXPECTED
if __name__=="__main__":main()
