# PPU load halfword algebraic indexed (LHAX)

[Power ISA v2.03 Book I, Load Halfword Instructions](https://powerpc.dev/general/PowerISA_203_Final_Public.pdf#page=63)
defines X-form primary 31, XO343, reserved final bit. The indexed effective
address adds RB to RA (or literal zero for RA0), modulo the 64-bit address
width. The two bytes read in big-endian order are sign-extended into the
full 64-bit RT; CR, XER and other registers are unchanged. Register aliases
are valid since the EA is evaluated before RT is written. As with the
existing LHA/LWAX and scalar memory paths, access is bounded by the current
Memory implementation; no additional physical alignment/MMU policy or
host access is inferred. Reserved encoding and inaccessible complete
halfword faults leave the old register state, memory and PC unchanged.

`make test-ppu-lhax` exercises 258176 edge/alias cases (all RT/RA/RB
identities, representative signed values, even/odd reachable EAs, RA0,
RB0 and wraparound), 65536 exhaustive halfwords using the exact observed
RT=RB alias, 32768 reserved encodings with inaccessible EA, 384 atomic
faults, and 30 sparse read cases. 49640444 checks. The independent oracle
forms the signed value using separate big-endian bytes and integer
arithmetic on the signed high byte, rather than a runtime sign-extension
helper. Both step and run(1) compare complete register state, model flag
state and memory; invalid instructions refuse before access. Native and
ASan/UBSan builds pass. Prior LWAX and Cell partial-vector memory tests
also pass. Unchanged baseline refuses the direct test's first valid LHAX.

## Independent actual static code evidence

The pinned open PSL1GHT `spurs.elf`, SHA-256
`a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6`,
contains canonical `lhax r25,r9,r25`, BE word `7f29caae`, at PPU
PC0x1677c and PC0x167bc. The same word appears in the pinned open
`sputhread.elf` at PC0x162d4 and 0x16314 and `spuparallel.elf` at PC0x167cc
and 0x1680c. These are direct disassembly witnesses, not reached
dynamically. The existing authentic SPURS startup observer with the
exception-queue review option retains precisely the earlier trace and
natural stop at unhandled import `aa6269a8`, PC0x1ff0a88, retired14218,
61 imports. No new SPURS instance, game start or original conformance
advance is claimed. The external plaintext fixtures are not bundled.
