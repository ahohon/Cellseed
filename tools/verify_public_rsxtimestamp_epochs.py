#!/usr/bin/env python3
"""Independent artifact check of the four-epoch open rsxtimestamp observer."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

PIN = 'a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4'
PIXELS = 1280 * 720
SUFFIXES = ('.rgb', '.xrgb-be', '.z24s8')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def replay(executable, fixture):
    with tempfile.TemporaryDirectory(prefix='cellseed-epochs-') as name:
        root = Path(name)
        prefix = root / 'capture'
        r = subprocess.run([executable, fixture, '--sdk-flip-xrgb-repeatable', prefix],
                           cwd=root, capture_output=True, text=True, timeout=180)
        require(r.returncode == 0 and not r.stderr, 'observer failed: '+r.stderr[-2000:])
        lines = r.stdout.splitlines()
        require(any('NATURAL genuine guest PUT accepted: 57 words' in line for line in lines),
                'first genuine publication missing')
        require('OBSERVER halt-after-accepted-PUT=budget pc=0x11794 opcode=0x0 detail=0x0 retired=21951 imports=111 initialized=3 acquired=9 released=9 GCMcontext=1 accepted_publications=1' in lines,
                'first publication checkpoint changed')
        expected = [f'EPOCH {epoch} accepted genuine CPU PUT=0x{put:x} buffer={(epoch-1)%2} '
                    f'rgb=0x{255-epoch:02x}{epoch:02x}00 retired={21951+(epoch-1)*2615} '
                    f'imports={111+(epoch-1)*15} report={3*epoch-2}/{3*epoch} label={epoch} WAITING'
                    for epoch, put in ((2, 0x11d4), (3, 0x12c4), (4, 0x13b4))]
        require([line for line in lines if 'accepted genuine CPU PUT=' in line] == expected,
                'publication sequence differs')
        boundary = [line for line in lines if line.startswith('EPOCH natural boundary ')]
        require(len(boundary) == 1 and boundary[0].startswith('EPOCH natural boundary model-limit pc=0x1ff0398 ')
                and 'detail=0xdc09357e ' in boundary[0]
                and 'put=0x13b4 get=0x13b4 current=0x2010149c ' in boundary[0]
                and boundary[0].endswith('retired=32347 imports=169 accepted=4 clock=800 done=0'),
                'bounded fifth-flip refusal changed')
        require('EPOCH final accepted=4 completed queries=4 resets=5 clock virtual us=800 no physical timing/game' in lines,
                'final epoch summary changed')
        captures = [prefix] + [root / f'capture.frame-{i}' for i in range(2, 5)]
        names = {p.name+s for p in captures for s in SUFFIXES}
        require({p.name for p in root.iterdir()} == names, 'unexpected or missing capture files')
        digests = []
        prior_x = {}
        for epoch, file in enumerate(captures, 1):
            rgb, raw, depth = (Path(str(file)+s).read_bytes() for s in SUFFIXES)
            require(len(rgb) == PIXELS*3 and len(raw) == len(depth) == PIXELS*4,
                    f'epoch {epoch}: invalid capture lengths')
            color = bytes((255-epoch, epoch, 0))
            require(rgb == color*PIXELS and raw[1::4] == color[:1]*PIXELS
                    and raw[2::4] == color[1:2]*PIXELS and raw[3::4] == color[2:]*PIXELS,
                    f'epoch {epoch}: RGB/backing mismatch')
            require(depth == b'\xff\xff\xff\x00'*PIXELS, f'epoch {epoch}: depth mismatch')
            buffer_id = (epoch-1)%2
            x = raw[::4]
            require(buffer_id not in prior_x or prior_x[buffer_id] == x, f'epoch {epoch}: raw X changed on reuse')
            prior_x[buffer_id] = x
            digests.append(tuple(map(sha, (rgb, raw, depth))))
        return digests


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('observer', type=Path)
    p.add_argument('fixture', type=Path)
    a = p.parse_args()
    exe, fixture = a.observer.resolve(strict=True), a.fixture.resolve(strict=True)
    require(fixture.is_file() and fixture.stat().st_size == 399272 and sha(fixture.read_bytes()) == PIN,
            'expected exact pinned public plaintext rsxtimestamp fixture')
    first = replay(exe, fixture)
    require(sha(fixture.read_bytes()) == PIN, 'fixture changed after replay')
    second = replay(exe, fixture)
    require(sha(fixture.read_bytes()) == PIN, 'fixture changed after repeat')
    require(first == second, 'capture output differs on repeat')
    for i, triple in enumerate(first, 1):
        print(f'epoch={i} RGB={triple[0]} XRGB={triple[1]} Z24S8={triple[2]}')
    print('PASS 4 epochs x 2 runs: exact RGB/depth and raw X reuse, 12 deterministic capture digests, fifth flip refused at 32347/169; logical timing only, no game or physical present')


if __name__ == '__main__':
    main()
