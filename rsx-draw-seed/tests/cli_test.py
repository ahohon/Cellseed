"""Run CLI on separate on-disk fixture snapshots and compare every RGBA byte."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
fixture = Path(__file__).resolve().parents[1] / "examples" / "make_fixture.py"
with tempfile.TemporaryDirectory() as tmp:
    fifo, vertices = Path(tmp) / "fifo.bin", Path(tmp) / "vertices.bin"
    subprocess.run([sys.executable, fixture, fifo, vertices], check=True)
    r = subprocess.run([exe, fifo, vertices], capture_output=True, check=True, text=True)
    label, stats, pixels = r.stdout.splitlines()
    assert label == "SYNTHETIC RSX COMMAND STUDY, SOFTWARE RASTER ONLY"
    assert stats == "scopes=1 vertices=3 sampled=16 covered=6"
    expected = ["2dc0faff" if x + y < 3 else "00000000" for y in range(4) for x in range(4)]
    assert pixels == "rgba8=" + "".join(expected)
    # Batched real scissor method: x=1,y=0,w=2,h=2 in the host's 4x4 convention.
    fifo, vertices = Path(tmp)/"scissor.bin", Path(tmp)/"scissor-vertices.bin"
    subprocess.run([sys.executable, fixture, fifo, vertices, "--scissor","1","0","2","2"],check=True)
    assert fifo.read_bytes()[:12] == struct.pack(">III",0x000808c0,0x00020001,0x00020000)
    clipped = subprocess.run([exe, fifo, vertices], capture_output=True, check=True, text=True)
    label, stats, pixels = clipped.stdout.splitlines()
    assert stats == "scopes=1 vertices=3 sampled=4 covered=3"
    expected = ["2dc0faff" if i in (1,2,5) else "00000000" for i in range(16)]
    assert pixels == "rgba8=" + "".join(expected)
    vertices.write_bytes(vertices.read_bytes()[:-1])
    fail = subprocess.run([exe, fifo, vertices], capture_output=True, text=True)
    assert fail.returncode == 2 and "outside local capture" in fail.stderr and not fail.stdout

print("RSXDrawSeed CLI: external snapshots -> exact RGBA8 and strict failure on truncation")
