# Public static1 diagnostic: registration and actual shader-bearing FIFO (isolated 0.71)

This separate capture-only opt-in `enable_gcm_flip_handler()` extends
the depth-tile-metadata profile; it does not permit any raster or
renderer path. The library-qualified `cellGcmSetFlipHandler` NID0xa41ef7e8
has void(vm::ptr<void(u32)> handler) ABI. Primary witness: pinned RPCS3
717274790b958e4383e6311b86243d21d65ba390,
[SetFlipHandler](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L625-L633).
The real guest descriptor is recorded, never converted into a host
function or invoked. Null clears, and a valid new descriptor replaces a
prior record. The void ABI preserves all GPRs. The model requires the
initialized main GCM context and original main module, a canonical
32-bit aligned fully readable two-word descriptor, original file-backed
executable entry with successful fetch, and exact initial main TOC
with readable non-executable biased anchor. The PPC64 ELF ABI
[section 3.5.2](https://refspecs.linuxfoundation.org/ELF/ppc64/PPC-elf64abi.html)
defines the usual TOC pointer as its start plus 0x8000: direct numeric
r2 need not be mapped. In this original ELF, .opd contains 0x300e0 and
.got begins 0x300f8, precisely matching recorded TOC0x380f8. This
single-module subset refuses other valid TOCs rather than guessing.
Preinit, wide/unaligned/unmapped pointer, non-executable/misaligned/trap
entry, wrong/unaligned/unmapped/executable TOC anchor are atomic
unhandled/model-limit/memory failures, as appropriate; prior record
retained. No synthetic callback delivery, flip completion or clock.
Old profiles remain unhandled.

Owned synthetic ELF tests real import thunks and executable callbacks
that would terminate with nonzero status if executed. 174 checks verify
register/replace/null/null/register, prior-record atomic invalid cases,
GPR preservation, descriptor memory, VRAM and FIFO state, and
bidirectional raster exclusion. Guest normal exit proves callbacks
not invoked in the owned test. Normal `make test-gcm-flip-handler`.

Unchanged external public static1 ELF SHA256
1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c,
RPCS3/ps3autotests commit b5cff063354cbfaa8027621f39561e4a2a1543dc,
not bundled or modified. Actual SetFlipHandler call at retired50866
records descriptor0x300e0, entry0x10984, toc0x380f8, anchor0x300f8.
Void r3 remains0x300e0 after50867. No invocation. Guest then continues
through actual address-to-offset queries and writes its first segment.
Natural model-limit pc0x136f4 opcode0x901c0000 after54125 retired,133
imports,277 TTY bytes. Guest PUT=0x127c, context current=0x3010127c,
GET=0x1000 and accepted_publications=0: this is an **attempted,
unaccepted publication**, not executed or replayed. First segment
0x1000..0x127c contains 636 bytes,159 words,45 packets.
Read-only capture diagnostic validates packet boundaries and known
shader/vertex address formats, checks actual local backing before
reading exact 48-byte FP and six 24-byte vertices. It neither writes
guest memory nor follows unproven jumps, consumes FIFO or renders.

Independent parser compares complete VP96B payload (method0xb80, 24
words) directly against pinned ELF VP container, and actual local
FP48B against pinned ELF FP container, byte-for-byte, no byte swap.
Captured actual vertex records contain square positions/UV and white
packed colors: six vertices in two triangles. Matrix upload begins at
constant256 and has sixteen actual 32-bit words. Draw packet starts
mode5, uses six vertices, and ends scope; no draw was executed.
SHA256:
- FIFO636B: 3afba6c2fae3017a43d97b1c8daa6bbf7424ef7134b95b72b67fe38b74139858
- VP96B: 263b2000a7513eba69da0133dd1406d985703d580e4963eba7675242020323c4
- FP48B: 56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472
- vertices144B: a3f1a2b969e6a3d8d636b38c50f62a5ee9735380ba463022b655caefe78cd11f
Five mutated observer log copies (FIFO mutation/truncation, FP offset
or byte mutation, vertex byte mutation) are rejected. No mutation of
original positive input. This is actual guest shader state acquisition,
not a physical console comparison or gameplay frame.

Optional `make test-public-static1-flip-handler STATIC1_ELF=path` runs
all prior real profiles and verifies two deterministic new captures.
Requires previously verified STWX dependency (core SHA
4c91cfe727f352a5d4da55825c5e1fe736b52760869e212ce2fdd2d1845bb19d).
