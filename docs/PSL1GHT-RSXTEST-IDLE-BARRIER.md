# Original rsxtest: bounded initial idle barrier

Explicit host-only enable_rsx_idle_barrier_model(index) admits a
single initial empty-pipeline transaction of three ordered groups:
backend release, matching acquire, backend release. It is not a
general asynchronous handler or a fallback for unsupported GPU work.
The caller-owned label index must be within the 256-slot bank and
cannot be reserved flip label 1.

The first GCM publication must begin at IO 0x1000 with reset REF,
no previous accepted publication, exactly the initial map/reset,
zero context pending events, no renderer/draw bridge, no report,
XRGB-clear/flip or other frame model, and no committed clear. Every
word in the 48-byte transaction is frozen and all six canonical
headers and three aligned offsets must match the one owned slot.
The first release is decoded using the reference byte swap, the
acquire must match that staged value, and the final release is
decoded independently. The whole label's 16-byte backing and
GET/PUT/REF control are verified before any write. Only the final
logical label word and actual consumed GET commit; no other bank
word, REF, timing, IRQ, renderer work or asynchronous wake is
generated. A mismatched wait, malformed or late packet, short
stream, foreign/unaligned/outside label, or prior work remains a
transactional refusal. A second publication is not another idle
model transaction. Previous strict and XRGB report/clear/flip
profiles are unchanged.

Primary evidence: pinned
[PSL1GHT rsxtest rsxutil.cpp](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtest/source/rsxutil.cpp)
calls waitRSXIdle then waitFinish with label 255. Its
[commands_impl.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librsx/commands_impl.h)
writes offset=16*index and swaps payload bytes0/2 for backend
release; NV406E acquire writes offset and unmodified comparison
value. Pinned RPCS3
[NV4097 backend release](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/NV47/HW/nv4097.cpp)
(blob bef2e68db3c6df933b67713197281a4b34a79408) checks aligned
offset, decodes payload and synchronizes the pipeline before the
label effect. The pinned
[NV406E acquire](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/NV47/HW/nv406e.cpp)
(blob 7cb11378a80dce4a46626360a8be5c6084090401) compares the actual
label and waits if unequal. This explicitly empty-model pipeline
has no queued draws or DMA, so only a logically satisfied staged
acquire is admitted; no physical synchronization or timing claim.

## Actual unchanged public witness

Original open rsxtest.elf SHA-256
b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b.
The original guest genuinely writes PUT at 0x1afb8 (0x913f0000),
retired 7673, with exactly the previously captured 12 BE FIFO
words SHA-256 25447f5b3a13b8682529de9b25091c0f870a8e01895e64d0fe710fa96ac553d6.
Slot255 before=0x1337c0d3, decoded release1=1, acquire=1,
release2=2. GET=PUT=0x1030, REF=0xffffffff, accepted publications=1
(idle barrier only). The full 4096-byte label bank is preserved
except the actual owned word. The guest genuinely reads value2
from that committed label at PC0x17ec0, opcode0x81490000,
retired7702 and naturally proceeds; no host forcing or branch
bypass. The next genuine unsupported PPU boundary is opcode
0xfc1e083a at PC0x3d2e8, retired 1,148,912 /123 imports. No
subsequent PUT or accepted work, draw, clear, frame, game or FPS.

Run make test-public-psl1ght-rsxtest-idle-barrier
RSXTEST_ELF=/path/to/rsxtest.elf. The test verifies authentic
guest execution and separate mutations at the first natural
PUT boundary: 16 rejecting variants (including strict profile),
five alternate owned slots/independent raw values, same-value
release, truncated and late packet, wrong acquire/offset/headers,
one-shot second-publication refusal, full bank comparison and
the real guest poll. Gating excludes reserved/out-of-range slot.

After the separate verified FMADD core was merged, the historical default idle observer stops at its exact pre-FMADD budget checkpoint (fetched real instruction/operands, not executed). The separately chosen `--fmadd` replay executes that one instruction and reaches the unsupported FMADDS boundary, see [FMADD](PPU-FMADD.md). The single accepted idle-only publication remains unchanged.
