# PPU store word indexed (STWX)

The Power ISA v2.03 [Book I, Store Word Indexed, p.46 (PDF p.69)](https://powerpc.dev/general/PowerISA_203_Final_Public.pdf#page=69) and the IBM PowerPC Architecture [Book I, p.65](https://bitsavers.trailing-edge.com/pdf/ibm/powerpc/SR28-5124-01_The_PowerPC_Architecture_May94.pdf#page=100) specify X-form opcode 31, XO 151, RS/RA/RB, reserved Rc. Effective address is RA (or literal zero when RA=0) plus RB, using existing 64-bit guest effective addresses; store the low 32 bits of RS in big-endian order to that address. No register or flag update. Source/address aliases read pre-instruction values. The existing bounded memory model supports unaligned ordinary scalar accesses and rejects unmapped or crossing-invalid ranges before any writes. This is not a claim about a physical alignment exception implementation.

Implementation extends only the existing non-update indexed load/store decode, using checked Memory::write(ea,4,...). No PRX shortcut, patched guest image, guessed import result or thread scheduler changes.

Independent full-state oracle: 393216 vectors, 131072 accepted/262144 rejected; exhaustive 32^3 RS/RA/RB combinations across six address modes and both reserved-bit values. Compare full GPR/FPR/VR/VSCR/CR/XER/FPSCR/LR/CTR/PC, all backing bytes, step and run, zero-budget, unaligned/cross-end/address wrap and self-overwrite. The QEMU differential generates a fresh owned PPC64 big-endian ELFv2, executes the authentic STWX instruction with 144 independent cases and compares 64 target bytes, all 32 GPRs, CR/XER/LR/CTR to an independent oracle and Cellseed. Local QEMU 10.0.13 was obtained as Debian qemu-user_10.0.13+ds-0+deb13u1_amd64.deb, SHA256 ca6ede739327a20ae5a3498230c8a3a9a072c586e131bc6bcc1201eb1725e336, verified against Debian package index. No QEMU binary or external diagnostic bundled.

```
make test-ppu-stwx-055 build/ppu_stwx_qemu_055
python tools/verify_ppu_stwx_qemu_055.py /path/to/qemu-ppc64 build/ppu_stwx_qemu_055
make build/inspect_public_stwx_055
python tools/verify_public_stwx_055.py build/cellseed build/inspect_public_stwx_055 /path/to/sys_event_flag.ppu.elf /path/to/sys_event_flag.expected
```

With the separately explicit seven-context 0.53 LV2 profile, the unchanged public event flag ELF advances past former unsupported STWX, pc 0x114ec, 176739 retired. Actual new stop is unhandled sysPrxForUser:0xaff080a4, pc 0x1ff00b8, 181981 retired. Exact 1917/2790 reference TTY bytes (+36) checked outside guest, SHA256 162d85ce282ebdbd06860da026886b5cdccb1c0063424eab7323ff0554f49ffa; no guest exit. Original six workers still live, three genuine queued event wakes, second pending guest sleep. Legacy no-provider default remains syscall 82 at 2713 retired. The older 0.53 observer is historical evidence of the prior opcode stop; this observer validates the new boundary. Pinned external ELF and reference continually verified unchanged, not bundled.

For replay of the preceding 0.53 seven-context evidence, the old observer now explicitly uses guest retirement budget 176739, not a purported unsupported STWX. The scheduler reports main PC 0x1b558 at budget exit, with the same full context counters and exact original 1881-byte TTY prefix; the new natural boundary above is separate. All preceding smaller context profiles are still verified independently.
