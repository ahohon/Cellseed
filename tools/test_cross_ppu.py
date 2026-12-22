#!/usr/bin/env python3
"""Build original freestanding PPU ELF64 guest code with external GNU Binutils."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
EXAMPLE = ROOT / "examples" / "ppu-cross"
ENV = dict(os.environ, LC_ALL="C")


def tool(prefix, name):
    command = shutil.which(prefix + name)
    if command is None:
        raise RuntimeError(f"missing {prefix + name}; set CROSS_COMPILE to the full tool prefix")
    return str(Path(command).resolve())


def execute(args, expected=0):
    completed = subprocess.run(
        [str(arg) for arg in args], capture_output=True, text=True, env=ENV, timeout=30
    )
    if completed.returncode != expected:
        raise RuntimeError(
            f"{' '.join(map(str, args))}: exit {completed.returncode}, expected {expected}\n"
            f"{completed.stdout}{completed.stderr}"
        )
    return completed.stdout, completed.stderr


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def verify_elf(path, abi, entry):
    data = path.read_bytes()
    require(data[:7] == b"\x7fELF\x02\x02\x01", f"{path.name}: expected big-endian ELF64")
    e_type, machine = struct.unpack_from(">HH", data, 16)
    actual_entry, phoff = struct.unpack_from(">QQ", data, 24)
    flags = struct.unpack_from(">I", data, 48)[0]
    phsize, phnum = struct.unpack_from(">HH", data, 54)
    require((e_type, machine, actual_entry, flags, phsize, phnum) == (2, 21, entry, abi, 56, 2),
            f"{path.name}: unexpected e_type/machine/entry/ABI flags/program header layout")
    executable = []
    data_segments = []
    for i in range(phnum):
        ty, fl, off, va, _, fsz, msz, align = struct.unpack_from(">IIQQQQQQ", data, phoff + i * phsize)
        require(ty == 1 and off + fsz <= len(data) and fsz <= msz and agree(va, off, align),
                f"{path.name}: expected two valid static PT_LOAD segments")
        if fl == 5:
            executable.append((off, va, fsz, msz))
        if fl == 6:
            data_segments.append((off, va, fsz, msz))
    require(len(executable) == len(data_segments) == 1, f"{path.name}: unexpected segment permissions")
    _, code_addr, _, _ = executable[0]
    data_off, data_addr, file_size, mem_size = data_segments[0]
    require(code_addr == 0x1000 and data_addr == 0x1F000 and mem_size - file_size == 8,
            f"{path.name}: unexpected text/data placement or BSS size")
    if abi == 1:
        descriptor = data_off + entry - data_addr
        require(data_off <= descriptor and descriptor + 24 <= data_off + file_size,
                f"{path.name}: entry descriptor not file-backed")
        target_pc, toc, environment = struct.unpack_from(">QQQ", data, descriptor)
        require(target_pc == code_addr and toc != 0 and environment == 0,
                f"{path.name}: incorrect .opd content from the GNU linker")


def agree(vaddr, offset, align):
    return align == 0x1000 and vaddr % align == offset % align


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--emulator", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--cross-prefix", default=os.environ.get("CROSS_COMPILE", "powerpc64-linux-gnu-"))
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    assembler, linker, readelf, objdump = (tool(args.cross_prefix, name) for name in ("as", "ld", "readelf", "objdump"))
    for name in (assembler, linker):
        print(execute([name, "--version"])[0].splitlines()[0])
    emulator = args.emulator.resolve()
    variants = [
        ("direct", [], 2, 0x1000, "--elf"),
        ("descriptor", ["--defsym", "CELLSEED_ELF_V1=1"], 1, 0x1F010, "--elf-v1"),
        ("sync", ["--defsym", "CELLSEED_SYNC=1"], 2, 0x1000, "--elf"),
        ("unsupported", ["--defsym", "CELLSEED_UNSUPPORTED=1"], 2, 0x1000, "--elf"),
    ]
    outputs = {}
    for variant, definitions, abi, entry, mode in variants:
        obj = args.out / f"{variant}.o"
        elf = args.out / f"{variant}.elf"
        execute([assembler, "-a64", "-mbig", "-mcell", *definitions, "-o", obj, EXAMPLE / "sum.S"])
        execute([linker, "-m", "elf64ppc", "-static", "--build-id=none", "-z", "max-page-size=0x1000",
                 "-T", EXAMPLE / "guest.ld", "-o", elf, obj])
        verify_elf(elf, abi, entry)
        (args.out / f"{variant}.headers.txt").write_text(execute([readelf, "-h", "-l", elf])[0], encoding="utf-8")
        (args.out / f"{variant}.disassembly.txt").write_text(execute([objdump, "-d", elf])[0], encoding="utf-8")
        relocs = execute([readelf, "-r", obj])[0]
        require("R_PPC64_ADDR16_HA" in relocs and "R_PPC64_ADDR16_LO" in relocs,
                f"{variant}: missing independent assembler relocations")
        require("There are no relocations in this file." in execute([readelf, "-r", elf])[0],
                f"{variant}: linked image still requires relocation")
        output, stderr = execute([emulator, mode, elf], expected=1 if variant == "unsupported" else 0)
        expected = (
            "stop=unsupported-instruction pc=0x1000 opcode=0x7c2004ac retired=0\nppu.r3=0\n"
            if variant == "unsupported" else
            "stop=syscall pc=0x1050 opcode=0x44000002 retired=35\nppu.r3=42\n" if variant == "sync" else
            "stop=syscall pc=0x104c opcode=0x44000002 retired=34\nppu.r3=42\n"
        )
        require(output == expected and not stderr, f"{variant}: unexpected emulator execution\n{output}{stderr}")
        outputs[variant] = elf
        print(f"ok  {variant}: {output.strip().replace(chr(10), '; ')}")

    output, _ = execute([emulator, "--elf", outputs["direct"], 4], expected=1)
    require(output.splitlines()[0] == "stop=budget pc=0x1010 opcode=0x00000000 retired=4",
            "expected the explicit four-instruction guest budget")
    print("ok  budget: limited to 4 guest instructions")
    _, stderr = execute([emulator, "--elf", outputs["descriptor"]], expected=1)
    require("entry is not a file-backed executable instruction" in stderr,
            "ELFv1 descriptor must not be executed as a direct entry")
    print("ok  wrong entry mode: ELFv1 descriptor rejected by --elf")
    print("6/6 external-toolchain cases passed")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, OSError, subprocess.SubprocessError, struct.error) as error:
        print(error, file=sys.stderr)
        sys.exit(1)

