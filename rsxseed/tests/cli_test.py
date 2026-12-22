"""Test the executable through its public render and inspect commands."""
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
example = Path(__file__).resolve().parents[1] / "examples" / "make_fixture.py"


def run(*args, expected=0):
    p = subprocess.run([exe, *args], check=False, capture_output=True, text=True)
    if p.returncode != expected:
        raise AssertionError((p.args, p.returncode, expected, p.stdout, p.stderr))
    return p


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    source = root / "synthetic.bin"
    subprocess.run([sys.executable, example, source], check=True)

    trace = run("inspect", source)
    assert len(trace.stdout.splitlines()) == 4, trace.stdout
    assert "method=0x1d90 value=0xff2765b1" in trace.stdout
    assert "method=0x0050 value=0x1234abcd" in trace.stdout

    ppm = root / "frame.ppm"
    run("render", source, ppm, "3", "2")
    golden = b"P6\n3 2\n255\n" + bytes.fromhex("2765b1") * 6
    assert ppm.read_bytes() == golden
    run("render", source, ppm, "1", "1", expected=1)
    assert ppm.read_bytes() == golden  # existing file was not overwritten
    raw = source.read_bytes()
    run("render", source, source, "1", "1", expected=1)
    assert source.read_bytes() == raw   # input was not overwritten

    broken = root / "truncated.bin"
    broken.write_bytes(bytes.fromhex("00081d9000000000"))
    no_output = root / "must_not_exist.ppm"
    fail = run("render", broken, no_output, "3", "2", expected=2)
    assert not no_output.exists() and "truncated" in fail.stderr
    expensive = run("inspect", source, "0", "0", "1", expected=2)
    assert "budget exhausted" in expensive.stderr and not expensive.stdout

print("RSXSeed CLI checks passed (synthetic fixture only)")
