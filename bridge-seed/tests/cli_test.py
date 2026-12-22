"""Public CLI test with two distinct PPC inputs. Test colors are synthetic."""
from pathlib import Path
import subprocess
import sys

binary = Path(sys.argv[1]).resolve()

for color, pixel in (("0x7f2468ac", "2468ac7f"), ("0xc002950e", "02950ec0")):
    p = subprocess.run([binary, color], capture_output=True, check=True, text=True)
    label, *rows = p.stdout.splitlines()
    assert label == "SYNTHETIC PPU-TO-HEADLESS DEMO, NOT PS3 GAMEPLAY"
    stats = dict(line.split("=", 1) for line in rows)
    assert stats["guest_retired"] == "14" and stats["fifo_methods"] == "3"
    assert stats["reference"] == "13572468"
    assert stats["fifo_be"] == f"00081d90{color[2:]}000000f00004005013572468"
    assert stats["rgba8"] == pixel * 6
    gold = b"P6\n3 2\n255\n" + bytes.fromhex(pixel[:6]) * 6
    assert bytes.fromhex(stats["ppm"]) == gold

p = subprocess.run([binary, "0xBAD"], capture_output=True, check=False, text=True)
assert p.returncode == 1 and not p.stdout and "color" in p.stderr
print("bridge CLI: two guest register colors -> different, byte-exact RGBA/PPM outputs")
