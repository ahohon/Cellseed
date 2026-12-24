"""Extract exact witnessed font bytes; no reconstruction or third-party reads."""
import hashlib
import pathlib
import struct
import sys
out, fifo, manifest = map(pathlib.Path, sys.argv[1:])
raw = fifo.read_bytes()
assert len(raw) == 3260 and hashlib.sha256(raw).hexdigest() == 'af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693'
for name, size in [('fragment',80), ('texture',16384), ('position',192), ('uv',128), ('color',256)]:
    g = (out / f'font-{name}-with-guards.bin').read_bytes()
    assert len(g) == size + 32
    (out / f'font-{name}-guest.bin').write_bytes(g[16:-16])
start = 0x1bc4 - 0x1030
assert struct.unpack_from('>I', raw, start)[0] == 0x00300b80
(out / 'font-vp-queued.bin').write_bytes(raw[start+4:start+4+48])
for line in manifest.read_text().splitlines():
    digest, filename = line.split()
    assert hashlib.sha256((out / filename).read_bytes()).hexdigest() == digest, filename
    print(filename, 'SHA-256 exact')
