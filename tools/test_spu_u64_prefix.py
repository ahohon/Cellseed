#!/usr/bin/env python3
"""Offline reproduction of the integer prefix and completed result of GCC's real uint64 conversion."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("source", "compiler", "assembler", "linker", "emulator", "state-check"):
        parser.add_argument("--"+key, required=True, type=lambda s: Path(s).resolve())
    args = parser.parse_args()
    with args.source.open("rb") as f:
        source = f.read(8193)
    if sha256(source).hexdigest() != "3cba3e2ea5df3ca7ca969868bd5dc8e3ad1750e740ddf0332c54eb3e03a30f85":
        raise SystemExit("not documented GCC float_unsdidf.c")
    caller = Path(__file__).resolve().parents[1] / "tests" / "spu_u64_prefix_caller.S"
    with tempfile.TemporaryDirectory() as tmp:
        cwd = Path(tmp)
        (cwd/"float_unsdidf.c").write_bytes(source)

        def run(*cmd, timeout=60):
            result = subprocess.run(cmd, cwd=tmp, stdin=subprocess.DEVNULL, capture_output=True, timeout=timeout)
            if result.returncode != 0 or result.stderr:
                raise SystemExit(f"{Path(cmd[0]).name} exit {result.returncode}: "
                                 f"{result.stderr.decode(errors='replace')} {result.stdout.decode(errors='replace')}")
            return result.stdout.decode("ascii")

        def check(name, digest):
            if sha256((cwd/name).read_bytes()).hexdigest() != digest:
                raise SystemExit(f"unexpected SHA-256 for {name}")

        if (run(args.compiler, "-dumpmachine").strip(), run(args.compiler, "-dumpfullversion").strip()) != ("spu","9.5.0"):
            raise SystemExit("not documented GNU SPU GCC 9.5.0")
        run(args.compiler, "-O2", "-ffreestanding", "-fno-builtin", "-S", "float_unsdidf.c", "-o", "wide64.s")
        check("wide64.s", "2d44cd766b2869ecac62687eb53bfa6ce4ce9475479cb810c5d953b2f0ef5de4")
        run(args.assembler, "-o", "wide64.o", "wide64.s")
        run(args.assembler, "-o", "wide64-caller.o", caller)
        run(args.linker, "-Ttext=0x100", "-Tdata=0x3000", "-e", "_start", "-o", "wide64.elf", "wide64-caller.o", "wide64.o")
        check("wide64.elf", "5d46854dc5f10ac3d3864ad6d632fae78fe3b621b2ea404525d350a8ffd0af8e")
        out = run(args.emulator, "--spu-elf", "wide64.elf")
        if out.splitlines() != ["stop=stop-and-signal pc=0x10c opcode=0x00002123 retired=50 signal=8483",
                                "spu.r3=1139802111,4293918720,1105199104,2097152"]:
            raise SystemExit("unexpected uint64 conversion return: " + out)
        print(out, end="")
        print(run(args.state_check, "wide64.elf", timeout=240), end="")


if __name__ == "__main__":
    main()
