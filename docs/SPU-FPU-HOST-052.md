# Optional combined FPU explicit host diagnostic (0.52)

Requires both independent 0.52 SPU patches: FESD and bounded interrupt
mailbox Class2 M profile, plus prior DSYNC and ordinary mailboxes.

Pinned external FPU ELF SHA256
`3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8`,
unchanged public RPCS3/ps3autotests revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`. Strict ELF metadata
profile rejects. Explicit legacy-note normal CLI with no host
provider still stops at RCHCNT channel29 PC0x4170, 254 retired.

Separate explicit host-owned diagnostic verifies entire initial
LS against pinned PT_LOAD. Ordinary interpreter reaches DSYNC wait
at PC0x41c4, #275; host explicitly drains actual ordinary word
0x0003f470, no response, DSYNC retires. Genuine WRCH30 at #276
PC0x41c8 admits opaque word0x01000000. Mask initially off M status
set, explicit host enables mask (one eligible request epoch, no
delivered IRQ), then guest waits RDCH29 at PC0x41cc, #277.
Host privileged read exactly 0x01000000, W1C M clears empty source.
No host writes, actual RDCH retry remains blocked at same PC and
zero retirement. Full GPR/FPSCR/PC/retirement, LS/RAM, queue/M state
and bad expected word rejection independently verified. Release and
ASan/UBSan verification passed. No host response, DMA, output, exit,
or game compatibility claim.

```sh
make all build/inspect_public_spu_fpu_host_052
python3 tools/verify_public_spu_fpu_host_052.py build/cellseed /path/spu_fpu.spu.elf
```

This optional combined diagnostic is separate from the independent
0.52 FESD and interrupt mailbox patches; neither depends on it.
No external ELF in the source.
