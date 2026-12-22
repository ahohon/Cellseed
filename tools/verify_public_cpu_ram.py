"""Run unmodified CPU fixtures in isolation and check both committed and pending data."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

from verify_public_cpu_open import identify, unique, verify

# Byte counts and SHA-256 of *.expected in the same pinned revision as the ELFs.
# No expected bytes, hashes or host paths are provided to the guest.
EXPECTED = {
    'ppu_integer_shift': (163200, 'c4d34723c5d43d316035a9b8ca7040cffaa669fb786ef120ddbfa549877949bd'),
    'ppu_integer_compare': (51424, 'f7a3ce602dd8b8cb505419380f3e580421e8b265f6dfa89607ae104e2f73b9b3'),
    'ppu_branch': (41490, '480e413102169c38de8965d3e9c3f5e56f734533924d05ce90397a995341eb8a'),
    'ppu_integer_logical': (226688, 'f9a4af85e1bf2acd91c6f8211bd7550599c96783603c4f4c2c869c3b7b4491f7'),
    'ppu_integer_rotate': (543360, 'e879586f8e934fb159dc1526765cf17e9e2b79f0cddbf46ececeb9165529b2ea'),
    'ppu_integer_arithmetic': (577696, '76b6a6967ce6ed89e11094eebd635ae0d782b7da71d9a9998405fadb3803732a'),
    'ppu_float_load': (1302, 'f8b7c78eb2483c3a7b4aaea2bdefd83d9e16d2cbed0cded2a23f472c70ef6c47'),
    'ppu_float_store': (1802, '3703083f3774858adbfb9c6ba53c19b50758fe6ab2bcf91161fd92a42ee9dd7e'),
    'ppu_float_compare': (68800, '434d95ae9f4b1b657d02958790a38f2bd1dcf3df6ecb48566f76ec163bc47df2'),
}
# Observed stop at the exit-time SC, after guest main has returned.
# PC, instructions retired, writes, bytes committed by the guest.
STOP = {
    'ppu_branch': (0x14b9c, 7715591, 0, 0),
    'ppu_integer_compare': (0x11b70, 11640301, 0, 0),
    'ppu_integer_shift': (0x11d00, 26917589, 2, 131072),
    'ppu_integer_logical': (0x129f0, 37069481, 3, 196608),
    'ppu_integer_rotate': (0x166e8, 101591938, 8, 524288),
    'ppu_integer_arithmetic': (0x13a44, 84233204, 8, 524288),
    'ppu_float_load': (0x113f8, 135971, 0, 0),
    'ppu_float_store': (0x11af8, 250063, 0, 0),
    'ppu_float_compare': (0x110a4, 13548374, 1, 65536),
}


def run_one(exe, source, observer):
    exe = exe.resolve(strict=True)
    name, row = identify(source)
    raw = source.read_bytes()
    if len(raw) != row[0] or hashlib.sha256(raw).hexdigest() != row[1]:
        raise ValueError('input changed after identifying SHA')
    with tempfile.TemporaryDirectory() as td:
        path = Path(td) / (name + '.ppu.elf')
        path.write_bytes(raw)

        def invoke(cmd, code):
            r = subprocess.run(cmd, cwd=td, capture_output=True, text=True, timeout=120)
            if r.returncode != code or r.stderr:
                raise ValueError(f'{name}: unexpected status {r.returncode}: {r.stderr[:300]}')
            if list(Path(td).iterdir()) != [path] or path.read_bytes() != raw:
                raise ValueError('host directory changed')
            return r.stdout.splitlines()

        def run(mode, budget):
            return invoke([exe, mode, path, str(budget)], 1)

        verify(name, row, lambda b: run('--lv2-cell-page', b))
        mode = '--lv2-cell-page-ramfs'
        budget = 150_000_000 if STOP[name][1] > 50_000_000 else 50_000_000
        lines = run(mode, budget)
        stop = unique(lines, 'stop=')
        status = unique(lines, 'lv2.ramfs.path=')
        dump = unique(lines, 'lv2.ramfs.data_hex=')
        written = bytes.fromhex(dump.partition('=')[2])
        print(f'{name}: {stop}; {status}')
        if run(mode + '-summary', budget) != [x for x in lines if x != dump]:
            raise ValueError('summary must only suppress data_hex')
        pc, retired, writes, committed = STOP[name]
        if stop != f'stop=unhandled-syscall pc={pc:#x} opcode=0x44000002 retired={retired}' or unique(lines,'lv2.unhandled_id=') != 'lv2.unhandled_id=988':
            raise ValueError('unexpected guest stop')
        before = run(mode + '-summary', retired - 1)
        if (unique(before, 'stop=') != f'stop=budget pc={pc:#x} opcode=0x00000000 retired={retired-1}'
                or unique(before, 'lv2.ramfs.path=') != status
                or any(x.startswith('lv2.unhandled_id=') for x in before)):
            raise ValueError('unexpected state one instruction before guest stop')
        if 'ppu.main_tls_initialized=1' not in lines or any(x.startswith(('lv2.exit_status=', 'lv2.tty.')) for x in lines):
            raise ValueError('unexpected TLS state, exit or TTY output')
        if len(written) != committed or status != (
            f'lv2.ramfs.path=/app_home/output.txt exists=1 open=1 bytes={committed} opens=1 writes={writes} closes=0'
        ):
            raise ValueError('RAMFS metadata mismatch')
        observed = invoke([observer.resolve(strict=True), path.name], 0)
        if observed[:3] != [' '.join(x for x in stop.split() if not x.startswith('opcode=')), status, dump]:
            raise ValueError('split execution changed guest state')
        pending = bytes.fromhex(unique(observed, 'pending_hex=').partition('=')[2])
        actual = written + pending
        size, digest = EXPECTED[name]
        if len(actual) != size or hashlib.sha256(actual).hexdigest() != digest:
            raise ValueError(f'{name}: {len(actual)}/{size} bytes, output mismatch')
        print(f'PASS: {len(written)} RAMFS + {len(pending)} pending = {size} bytes, SHA-256 matches; no guest exit')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator', type=Path)
    p.add_argument('elf', type=Path, nargs='+')
    p.add_argument('--observer', type=Path)
    args = p.parse_args()
    observer = args.observer or args.emulator.with_name('inspect_cpu_output' + args.emulator.suffix)
    try:
        for path in args.elf:
            run_one(args.emulator, path, observer)
    except (OSError, ValueError, subprocess.SubprocessError) as e:
        p.exit(1, f'public RAMFS proof: {e}\n')
