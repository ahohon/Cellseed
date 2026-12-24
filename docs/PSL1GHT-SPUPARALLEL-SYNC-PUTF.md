# Cellseed Mode 2: fenced sync PUTF4

Base: public Cellseed commit 8ec5fa930f6821dd4f92d813ab8894cbfe71889e, frozen source ZIP SHA256 349dd0340722ffa9fbd9368c10ffd408362b952228b32892fc512720d5007490.
Pinned unmodified open MIT PSL1GHT spuparallel.elf SHA256 31cadff9c70795e4b1d85d69aa77cddd31fd5e88873983547ba693b652f7f394. Public source spuparallel/spu/source/main.c send_response publishes response via mfc_put then sync via mfc_putf on TAG, explicitly commenting that fence orders response before sync and array writeback before sync; ppu source signals the six threads, polls sync and prints array, joins group. No commercial content, no image or fixture shipped.
The synchronous bounded model does not model asynchronous queues or general MFC fence timing. Opt-in admits exactly one sync PUTF4 after two successful GET/tag epochs and two actual synchronous PUTs from this SPU, with tag1, same owned first mapping, owner arg0+12, same verified GET32 structure offset in LS, sync initially zero, committed response one, LS word one, and guarded nonoverlap. Completion is only after exact four-byte copy; no unrelated tag, generic PUTF, implicit third tag query, SPU or PPU wake, nor image-close success. Whole-span read/copy and protected owner validation precede command issue. Strict SFX remains default; actual open guest uses existing explicit experimental tainted SFX.
Release: 491 direct cases, 1973 checks comparing 642514944 whole LS/mapping bytes including unmap after authorization refusal; existing strict SFX stops at its previous position; response-only gate still stops at PUTF4 with old memory intact.
New original run: 6 contexts each 285 retired, 2 GETs, 3 PUTs, true third tag status consumed, actual signal read/write, actual STOP0x102 status0. 104164 PPU retired, 289 imports, 1043 TTY bytes. Actual array values 2..48 (24 words). Actual join successful cause2/status0. Original next stop sysPrxForUser:e0da8efd (image close), PC 0x1ff054c: existing close requires no initialized group references; sample source joins but does not destroy group. No fake close/destroy. Actual whole LS/source GET proof 3146016 bytes, 3 separate PUT stages 7864320 bytes each; independent six observed startup snapshots +48 poisoned undefined argument variants compare 325589760 bytes, only synthetic replay signals explicitly separate from natural execution.
Verification (the external pinned open fixture is never bundled):

```sh
make test-public-psl1ght-spuparallel-sync-putf SPUPARALLEL_ELF=/path/to/finalized/spuparallel.elf
```

Public ABI/source: [PSL1GHT spuparallel sample](https://github.com/ps3dev/PSL1GHT/tree/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/spu/spuparallel).
