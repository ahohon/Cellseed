"""Check the authored shader words and actual fields whose masks are consumed by the capture."""
from pathlib import Path
import struct, subprocess, sys, tempfile
def main():
    cc=sys.argv[1]
    bank=Path(__file__).resolve().parent.parent/"vp-mov-reference"
    with tempfile.TemporaryDirectory() as td:
        for name,count in (("identity",2),("bound_pos",4),("original",2)):
            obj=Path(td)/(name+".vpo")
            subprocess.run([cc,"-quiet","-profile","rsx_vp","-bin","-o",str(obj),str(bank/(name+".vcg"))],check=True)
            data=obj.read_bytes();magic,version,profile,size,offset,n=struct.unpack_from(">IHHIII",data)
            if (magic,version,profile,size)!=(0x52535853,1,1,len(data)) or offset<64 or offset%16 or n!=count*16 or n+offset>len(data):
                raise ValueError("unexpected fixture .vpo header for "+name)
            fields=struct.unpack_from(">IIIHHB",data,36)
            if fields!=(3,0x4000,0,count,0,1):raise ValueError("unexpected compiler metadata for "+name)
            if data[offset:offset+n]!=bytes.fromhex((bank/(name+".hex")).read_text()):raise ValueError("mismatch: "+name)
            print(f"{name}: {n} bytes, ATTR mask 3, output mask 0x4000, unrelocated slot 0, reg group 1")
if __name__=="__main__":main()
