#!/usr/bin/env python3
"""Offline, optional external-source test. Not the historical ps3autotests binary."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[1]
AUX=ROOT/"examples"/"tty-source-rebuild"
CPP="dacad9534dec184f54a5f4fd5cd897fa6b9eae364f8aed0058172615e56d4451"
OUT="03ba204e50d126e4674c005e04d82e84c21366780af1f43bd54a37816b6ab340"


def run(argv):
    proc=subprocess.run([str(x) for x in argv],capture_output=True,timeout=45)
    if proc.returncode:
        raise RuntimeError(f"{Path(argv[0]).name} exit={proc.returncode}: {proc.stderr.decode(errors='replace')}")
    return proc.stdout


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source",type=Path,required=True)
    p.add_argument("--expected",type=Path,required=True)
    p.add_argument("--emulator",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    p.add_argument("--gxx",default=os.getenv("PPC_GXX","powerpc64-linux-gnu-g++"))
    p.add_argument("--cross-prefix",default=os.getenv("CROSS_COMPILE","powerpc64-linux-gnu-"))
    a=p.parse_args()
    source=a.source.resolve(); expected=a.expected.read_bytes()
    if hashlib.sha256(source.read_bytes()).hexdigest()!=CPP or hashlib.sha256(expected).hexdigest()!=OUT:
        raise ValueError("input does not match pinned CPU/basic source and reference output")
    out=a.out.resolve();out.mkdir(exist_ok=True,parents=True)
    asm=out/"main.s";app=out/"main.o";crt=out/"runtime.o";elf=out/"rebuilt-basic.elf"
    run([a.gxx,"-x","c++","-std=c++17","-m64","-mbig-endian","-mcpu=cell","-mabi=elfv2","-O2",
         "-fno-exceptions","-fno-rtti","-fno-pie","-fno-stack-protector","-fno-asynchronous-unwind-tables",
         "-nostdinc","-I",AUX/"include","-S",source,"-o",asm])
    for src,obj in ((asm,app),(AUX/"start.S",crt)):
        run([a.cross_prefix+"as","-a64","-mbig","-mcell",src,"-o",obj])
    symbols=run([a.cross_prefix+"nm","-u",app]).decode().splitlines()
    if not any(s.split()[-1]=="puts" for s in symbols):
        raise ValueError("target compiler did not lower this literal printf to puts")
    run([a.cross_prefix+"ld","-m","elf64ppc","-static","--build-id=none","-z","max-page-size=0x1000",
         "-T",AUX/"guest.ld","-o",elf,crt,app])
    report=run([a.emulator.resolve(),"--lv2",elf,"10000"])
    # Git's expected file is a text line; our captured bytes include its LF.
    safe=(expected.replace(b"\\",b"\\\\").replace(b'"',br'\"').replace(b'\n',br'\n'))
    wanted=b"lv2.tty.channel=1 bytes="+str(len(expected)).encode()+b' text="'+safe+b'"'
    if wanted not in report.splitlines() or b"lv2.exit_status=0" not in report.splitlines():
        raise ValueError("guest capture differs from the upstream expectation: "+repr(report))
    print(run([a.gxx,"--version"]).splitlines()[0].decode())
    print(report.decode().strip())
    print("verified: pinned public basic.cpp content, recompiled and linked to Cellseed test CRT/puts; not original ELF")


if __name__=="__main__":
    try: main()
    except (OSError,ValueError,RuntimeError,subprocess.TimeoutExpired) as e:
        print(str(e),file=sys.stderr);sys.exit(1)
