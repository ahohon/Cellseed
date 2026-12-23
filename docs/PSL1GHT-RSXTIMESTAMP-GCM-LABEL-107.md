# GCM label address query with actual guest CPU initialization

The explicit mapper-backed GCM profile optionally admits
`cellGcmSys:0xf80196c1` gcmGetLabelAddress. Primary pinned PSL1GHT header
declares `u32* gcmGetLabelAddress(const u8 index)`; pinned export identifies
the NID. Reference implementation returns the live context label base plus
16 times index, and the label base is the reports allocation.
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/rsx/gcm_sys.h
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/libgcm_sys/exports.h
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_rsx.cpp

The owned initialized model bank has 256 16-byte entries; all canonical
indices return the actual guest address. Noncanonical full-register values
outside u8, absent context, foreign CPU/address space or wrong TLS owner
are explicit model limits. Query modifies only r3; no host pointer, label
mutation, producer signal, GET/PUT advance, IRQ or flip completion. The
disabled profile retains precisely the prior unhandled import.

Direct tests query every index against guest-written unique label data,
checking all 1024 words after each query (262144 nonmutation comparisons),
control registers, invalid/disabled/absent/foreign/TLS behavior. The unchanged
pinned open rsxtimestamp ELF (separately supplied, SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) queries
index255 at retired13,731 and receives guest EA0x60300ff0 while label remains
0x1337c0d3 (the existing reference-model sentinel, not a physical hardware
claim). It then genuinely executes STW 0x912a0000 (r9=0, r10=label EA) at
retired13,741, changing the first word to zero. Guest executes flip-status
reset, marking waiting rather than completion. New natural unhandled
boundary: gcmSetGraphicsHandlerEx NID0xd01b570d at PC0x1ff0408,
guest OPD argument0x50668, retired13,787 /96 attempted imported calls.
GCM model context remains initialized; FIFO publications/physical frames/game
execution remain absent and private stdout/log retain exact 59 bytes.

Run `make test-public-psl1ght-rsxtimestamp-gcm-label PSL1GHT_ELF=/path/to/rsxtimestamp.elf`.
The previous `--gcm-mmapper` run retains its label-query boundary.
