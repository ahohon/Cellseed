# SPU halfword addition and ordinary indirect branch-with-link (0.47)

Primary specification: [IBM SPU ISA v1.2, January 27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
pages 58 (AH) and 181 (BISL).

* **AH**, RR opcode 0x0c8: add the corresponding eight architectural
  16-bit halfwords modulo 65536. There is no carry across lanes, no
  overflow/condition update, no memory access, and source/destination
  aliases are safe.
* **BISL**, RR opcode 0x1a9: for the ordinary zero-control form only,
  read the target from RA's preferred word, align down to a four-byte
  instruction address, and apply the existing fixed 256 KiB local-store
  address mask. The link is the masked address of the next sequential
  instruction, placed in RT's preferred word, with the other words zero.
  The original target is captured before committing RT, even when RT = RA.
  No interrupt state is modeled. Every nonzero control/reserved field,
  including E, D, and E+D, remains unsupported with no architectural
  mutation; no interrupt behavior is approximated.

Owned tests compare full register, FPSCR, local-store, PC, decoded
result and retirement state against independent oracles for both step
and run(1). **65,856** AH state cases (all 65,536 halfword values,
edge/carry lanes, five alias patterns); **1,088** ordinary BISL cases
(all register indices, discarded address bits, high-address wrap,
RT=RA and distinct forms, full LS at final instruction/target wrap);
all **127** nonzero BISL control fields reject without change.

## Authentic public fixture progress (still incomplete)

The unchanged public GPLv2 RPCS3/ps3autotests SPU ELF binaries at pinned
revision `b5cff063354cbfaa8027621f39561e4a2a1543dc` are linked in
[SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md); tested separately,
not redistributed. The strict GNU-only loader still refuses them by
its original metadata profile. Only the explicit
`--spu-elf-legacy-name` profile loads them.

| Original input | Before 0.47 | After 0.47 |
|---|---|---|
| ALU, SHA c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f | 127 retired; AH 0x19008182 at 0x28c | 163 retired; unsupported 0x01e00e82 at 0x16d30 |
| FPU, SHA 3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8 | 40 retired; BISL 0x35200180 at 0xb0 | 67 retired; unsupported 0x59c08182 at 0x1c8 |

Read-only observer independently checks entire loaded 256 KiB LS against
the two pinned file-backed PT_LOAD ranges and original zero-filled
memory. The first natural ALU AH writes four zero words and advances
to 0x290 (the synthetic state cases additionally test nonzero/wrapping
sums). The natural FPU BISL writes link 0x000000b4, other three words
zero, and branches to 0x290. Each actual operation's full GPR, FPSCR,
entire LS, PC, and retirement checked; deliberately incorrect expected
bit is rejected for both. The normal CLI reaches the exact next
unsupported instruction with return code 1, source ELF unchanged.
No successful guest completion, output, frame or FPS is claimed.

```sh
make all test-spu-halfword-link-047 build/inspect_public_spu_halfword_link_047
python3 tools/verify_public_spu_halfword_link_047.py build/cellseed /path/spu_alu.spu.elf /path/spu_fpu.spu.elf
```

The previous 0.46 ROTQBY observer can still verify its old natural prefix
in later versions with the explicit `--boundary` option, rather than
assuming the AH/BISL instructions remain unsupported:

```sh
make build/inspect_public_spu_legacy_046
python3 tools/verify_public_spu_legacy_046.py build/cellseed /path/spu_alu.spu.elf /path/spu_fpu.spu.elf --boundary
```

No external ELF, SDK, copyrighted software or console assets are shipped.
