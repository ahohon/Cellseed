"""Authenticated FIFO state and explicit gaps: no physical initial state claim."""
import struct,hashlib,sys
from pathlib import Path
fifo,source,header=map(Path,sys.argv[1:]); raw=fifo.read_bytes()
assert hashlib.sha256(raw).hexdigest()=="af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693"
assert hashlib.sha256(source.read_bytes()).hexdigest()=="d79743792392d685af5f751fa021b81f95f5d28d09cb6bb966b9abdcbc6e348f"
s=source.read_text();h=header.read_text()
for x in ('rsxSetDepthTestEnable(context,GCM_TRUE);','rsxSetDepthFunc(context,GCM_LESS);','rsxSetDepthWriteEnable(context,1);','rsxSetFrontFace(context,GCM_FRONTFACE_CCW);','rsxSetZMinMaxControl(context,GCM_FALSE, GCM_TRUE, GCM_FALSE);','rsxSetClearDepthStencil(context,0xffffff00);','rsxSetClearColor(context,color);'):
 assert x in s,x
words=struct.unpack('>815I',raw);at=0;p={};written=set()
while at<len(words):
 head=words[at];n=(head>>18)&2047;m=head&0x1ffc;sub=(head>>13)&7;ni=bool(head&0x40000000)
 assert n and at+n<len(words);io=0x1030+4*at;p[io]=(m,sub,words[at+1:at+n+1])
 if sub==0 and io<0x1b84:
  written.update(m if ni else m+4*i for i in range(n))
 at+=n+1
assert at==815
def check(io,m,*values):assert p[io]==(m,0,tuple(values)),(hex(io),p[io])
for io in (0x1030,0x1154):check(io,0x324,0x01010101)
for io in (0x1040,0x1164):check(io,0xa00,0x05000000,0x02d00000)
for io in (0x1058,0x107c,0x117c,0x11a0):check(io,0xa20,0x44200000,0x43b40000,0x3f000000,0,0x44200000,0xc3b40000,0x3f000000,0)
for io in (0x10a0,0x11c4):check(io,0x8c0,0x05000000,0x02d00000)
for io in (0x10ac,0x11d0):check(io,0xa74,1)
for io in (0x10b4,0x11d8):check(io,0xa6c,0x201)
for io in (0x10bc,0x11e0):check(io,0x368,0x1d01)
for io in (0x10c4,0x11e8):check(io,0xa70,1)
for io in (0x10cc,0x11f0):check(io,0x1834,0x901)
check(0x10f8,0x208,0x090a0145,0x1400,0x0f57afc0,0x0ee72f40,0,0x40)
check(0x1200,0x1a00,0x0ee62c00,0x0001a529);check(0x120c,0x1a10,0xaae4);check(0x1214,0x1a18,0x00800080)
check(0x121c,0x1840,0x00100200);check(0x122c,0x1a14,0x02022000);check(0x1234,0x1a08,0x10030303)
check(0x123c,0x1d90,0);check(0x1244,0x1d8c,0xffffff00);check(0x124c,0x1d94,0xf3);check(0x125c,0x1d78,0x10)
for io in (0x1698,0x1afc):check(io,0x1478,0)
for io in (0x16b4,0x1b18):check(io,0x1808,5)
for io in (0x16bc,0x1b20):check(io,0x1824,*[0xff000000|(j*256) for j in range(24)])
assert all(x not in written for x in (0x183c,0x310,0x304,0x374))
for name,num in [('NV40TCL_CULL_FACE_ENABLE',0x183c),('NV40TCL_BLEND_ENABLE',0x310),('NV40TCL_ALPHA_TEST_ENABLE',0x304),('NV40TCL_COLOR_LOGIC_OP_ENABLE',0x374)]:
 assert any(line.startswith('#define') and line.split()[1:]==[name,f'0x{num:08x}'] for line in h.splitlines())
print("815 actual FIFO words SHA-256 verified; pinned main.cpp source verified.")
print("Actual viewport/scissor 1280x720, depth test LESS/write, smooth, full color mask, CCW, Z24S8 clear ffffff00/color0, depth clamp, user clip disabled, two U16 index draws, actual texture state.")
print("No cull/blend/alpha-test/logic-op enable setter in the checked scene packet stream. Initial disabled is EXPLICIT offline reference assumption, not calibrated PS3 state.")
print("Font draw and all later activity omitted. No live guest transaction acceptance.")
