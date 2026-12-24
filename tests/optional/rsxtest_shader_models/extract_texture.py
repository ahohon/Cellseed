"""Pin read-only guarded texture and FP spans from the original witness."""
from pathlib import Path
import hashlib

for name, extent, guarded_sha, raw_sha in (
    ("texture", 65536, "a724bccba998a834c8039ffa24b4aed640c2340af8f2e901386023993b8c61e6",
     "7e3b3a3093c47e257be5d0e5e3f02c0e248f101d6571c8669d7695283b56391a"),
    ("fragment", 640, "79f9c9d4a0e6e28f4ab0d3de67027561f62bd049461faf734aafc7cb98fe27d6",
     "4ccd799656b4afdc8b90f8756245c2e0c066d246a8dc5d58710c9a8da712a8f3"),
):
    guarded = Path(name + "-with-guards.bin").read_bytes()
    assert len(guarded) == extent + 32
    assert hashlib.sha256(guarded).hexdigest() == guarded_sha
    raw = guarded[16:-16]
    assert len(raw) == extent and hashlib.sha256(raw).hexdigest() == raw_sha
    Path(name + "-guest.bin").write_bytes(raw)
    print("Pinned", name, "original backed bytes", extent, raw_sha, "after genuine FIFO rollback")
