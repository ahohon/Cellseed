"""Generate exact previously verified standalone engine without its CLI driver."""
import sys,hashlib
from pathlib import Path
src=Path(sys.argv[1]).read_bytes()
assert hashlib.sha256(src).hexdigest()=="54aed54196e4d9ed2e7d33badab5f3c7d57b98bd02d0921324abf22e78f3d687"
marker=b"int main(int argc,char** argv){"
assert src.count(marker)==1
Path(sys.argv[2]).write_bytes(src.split(marker)[0])
