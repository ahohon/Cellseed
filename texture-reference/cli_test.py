"""Produce two small independent snapshots, then check the binary probe entry point."""
import pathlib
import struct
import subprocess
import sys
import tempfile

exe = pathlib.Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as d:
    p, m = pathlib.Path(d)/"state", pathlib.Path(d)/"memory"
    p.write_bytes(struct.pack(">15I",0x00081a00,4,0x0001a529,0x00041a10,0xaae4,
                              0x00041a18,0x00020002,0x00041840,0x0010000c,0x00041a0c,
                              0x80000000,0x00041a14,0x01012000,0x00041a08,0x00030303))
    m.write_bytes(bytes.fromhex("ddeeccff 31c014ef 8cf28107 deadbeef d565ee3e 04284799"))
    def probe(u,v):return subprocess.run([exe,p,m,u,v],text=True,capture_output=True)
    for u,v,rgba in [("0","0","c014ef31"),("32768","0","f281078c"),
                     ("-1","32768","65ee3ed5"),("999999","999999","28479904")]:
        r=probe(u,v)
        assert r.returncode==0 and r.stdout==f"reference size=2x2 rgba8={rgba}\n"
    assert probe("1.0","0").returncode==2
    m.write_bytes(m.read_bytes()[:-1])
    fail=probe("0","0")
    assert fail.returncode==2 and not fail.stdout and "outside" in fail.stderr
print("texture-probe: independent byte inputs, four exact texels and explicit failures PASS")
