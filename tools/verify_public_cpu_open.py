#!/usr/bin/env python3
"""Check an exact historical sys_fs_open stop without shipping/fetching any guest file."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

REV = 'b5cff063354cbfaa8027621f39561e4a2a1543dc'
# size, SHA-256, PC of real sc, retired at syscall
CASES = {
    'ppu_branch': (168068, '14d65004edb66cc6b8332dffc378fcc389575f66de499ff9f8165424959045ca', 0x17654, 3629),
    'ppu_integer_compare': (98204, 'f5a32bf8c64faebb6132cff8aaea9fe7ce60c602a4273925a4fb5f62977b62fa', 0x14628, 3629),
    'ppu_integer_shift': (98652, '8f10a432b5ed028774f73cc856c31eef2ef582f37daf3bbb5e08808536e981bf', 0x147b8, 3630),
    'ppu_integer_logical': (165776, 'c3e76c467e3600096a85b85e5eb3420b5b94d34081c613135e86d3191141f632', 0x154a8, 3630),
    'ppu_integer_rotate': (172536, '92f95e8825e8ec1824f1bfe54c85bd1e6b0930bef3fe46b761753511065bafa1', 0x191a0, 3631),
    'ppu_integer_arithmetic': (167796, '408ef86c0711ff7add40106983f90754f52533b9c434335a527af61b644a5c5d', 0x164fc, 3631),
    'ppu_float_load': (96932, 'f7d02c604df1a2cffa5196bfbfb2821c389a63a6b32fe3449dd6b93117a8e22a', 0x13eb0, 3629),
    'ppu_float_store': (97084, '4d9926386534a799be2bc043c13ada5aa0f6a46029e42ed807f901c88fd03aee', 0x145b0, 3630),
    'ppu_float_compare': (98072, 'cf9dec6c81db1d1b5e587b4fbd7bad78c3e4d519304a8bb6f2dbd40788ce0428', 0x13b5c, 3710),
}

def identify(path):
    size = path.stat().st_size
    choices = [(name, row) for name, row in CASES.items() if row[0] == size]
    if not choices: raise ValueError(f'{path}: not a pinned original size')
    with path.open('rb') as guest:
        data = guest.read(size + 1)
    if len(data) != size or data[:6] != b'\x7fELF\x02\x02':
        raise ValueError(f'{path}: not the pinned plaintext BE64 ELF')
    digest = hashlib.sha256(data).hexdigest()
    for name,row in choices:
        if digest == row[1]: return name,row
    raise ValueError(f'{path}: SHA-256 is not pinned')

def unique(lines, prefix):
    found = [s for s in lines if s.startswith(prefix)]
    if len(found) != 1: raise ValueError(f'expected one {prefix}, got {found!r}')
    return found[0]

def observe(exe, path, budget):
    proc = subprocess.run([exe, '--lv2-cell-page', path, str(budget)], capture_output=True,
                          text=True, timeout=30, check=False)
    if proc.returncode != 1:
        raise ValueError(f'unexpected emulator status {proc.returncode}: {proc.stderr[:250]}')
    return proc.stdout.splitlines()

def verify(name, row, invoke):
    _,sha,pc,at = row
    observations=[]
    for budget in (at-1, at, 100000):
        lines = invoke(budget)
        early = budget < at
        reason = 'budget' if early else 'unhandled-syscall'
        retired = min(budget,at)
        stop = f'stop={reason} pc={pc:#x} opcode=0x{"00000000" if early else "44000002"} retired={retired}'
        if unique(lines,'stop=') != stop or unique(lines,'prx.calls=') != 'prx.calls=18':
            raise ValueError(f'{name} at budget {budget}: unexpected state; got {lines!r}')
        if unique(lines,'ppu.main_tls_initialized=') != 'ppu.main_tls_initialized=1':
            raise ValueError(f'{name}: unexpected TLS state')
        ids = [s for s in lines if s.startswith('lv2.unhandled_id=')]
        if ids != ([] if early else ['lv2.unhandled_id=801']):
            raise ValueError(f'{name}: unexpected raw syscall {ids!r}')
        if any(s.startswith(('lv2.tty.channel=', 'lv2.exit_status=', 'lv2.exit_code=', 'prx.unhandled=')) for s in lines):
            raise ValueError(f'{name}: unexpected guest output, exit, or import stop')
        observations.append({'budget':budget,'stop':reason,'retired':retired,'pc':hex(pc),
                             'raw_syscall':None if early else 801,'prx_calls':18})
    return {'program':name,'sha256':sha,'profile':'--lv2-cell-page','upstream_commit':REV,
            'observations':observations}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emulator',type=Path,required=True)
    parser.add_argument('elf',type=Path,nargs='+')
    opts=parser.parse_args()
    try:
        # Validate all inputs before running any; never download or modify them.
        checked=[(p.resolve(),*identify(p)) for p in opts.elf]
        for p,name,row in checked:
            result=verify(name,row,lambda budget:observe(opts.emulator.resolve(),p,budget))
            print(json.dumps(result,sort_keys=True))
    except (OSError,ValueError,subprocess.TimeoutExpired) as exc:parser.exit(1,f'{exc}\n')
if __name__=='__main__':main()
