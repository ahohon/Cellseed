"""Cross-check NIDs against *this exact* public ELF's slot -> executable symbol, not a guessed catalog."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
SHA='ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b'
def inventory(path):
    if not path.is_file():raise ValueError('input is not a regular file')
    with path.open('rb') as f:b=f.read(196633)
    if len(b)!=196632 or hashlib.sha256(b).hexdigest()!=SHA:raise ValueError('expected pinned public primitives.ppu.elf')
    def rd(fmt,off):return struct.unpack_from('>'+fmt,b,off)
    def string(blob,off):return blob[off:blob.index(b'\0',off)].decode('ascii')
    off=rd('Q',40)[0];ss,n,si=rd('HHH',58);secs=[rd('IIQQQQIIQQ',off+i*ss) for i in range(n)]
    def content(sec):return b[sec[4]:sec[4]+sec[5]]
    names=content(secs[si]);sd={string(names,s[0]):s for s in secs}
    def vread(sec,va,n):
        s=sd[sec];o=va-s[3]
        if o<0 or o+n>s[5]:raise ValueError('address not in expected section')
        return content(s)[o:o+n]
    symbols={};st=sd['.symtab'];strs=content(secs[st[6]])
    for no,info,_,sidx,va,sz in struct.iter_unpack('>IBBHQQ',content(st)):
        if sidx<n and string(names,secs[sidx][0])=='.sceStub.text' and info&15==2:
            symbols[va]=string(strs,no)
    mods=[];total=0
    for start in range(0,sd['.lib.stub'][5],44):
        version,flags,count,z1,z2,name,nids,slots,*tail=struct.unpack_from('>IHH9I',content(sd['.lib.stub']),start)
        if (version,flags,z1,z2)!=(0x2c000001,9,0,0) or any(tail):raise ValueError('unexpected descriptor')
        resid=sd['.rodata.sceResident'];module=string(content(resid),name-resid[3]);items=[]
        for i in range(count):
            nid=int.from_bytes(vread('.rodata.sceFNID',nids+4*i,4),'big');stub=int.from_bytes(vread('.data.sceFStub',slots+4*i,4),'big')
            items.append(dict(nid=f'0x{nid:08x}',stub=f'0x{stub:x}',name=symbols[stub]));total+=1
        mods.append({'module':module,'imports':items})
    if total!=31:raise ValueError('wrong import count')
    calls=[]
    for site,expected in [(0x12878,0x1c4d0),(0x128e4,0x13d40),(0x13d64,0x1fb20),(0x12944,0x11594),(0x115cc,0x1fd20),(0x11648,0x1fd60)]:
        op=int.from_bytes(vread('.text',site,4),'big');disp=op&0x3fffffc;disp=disp-(1<<26) if disp&(1<<25) else disp
        if op>>26!=18 or op&3!=1 or site+disp!=expected:raise ValueError('unexpected call instruction')
        calls.append({'site':f'0x{site:x}','target':f'0x{expected:x}'})
    return dict(sha256=SHA,executed=False,modules=mods,calls=calls)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('elf',type=Path);print(json.dumps(inventory(p.parse_args().elf),indent=2))
