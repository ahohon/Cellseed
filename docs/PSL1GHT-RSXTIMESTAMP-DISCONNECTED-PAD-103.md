# Public rsxtimestamp disconnected pad configuration (0.103 proof)

The isolated, explicitly enabled single-process startup profile binds only
`sys_io:0x1cf98800` (ioPadInit). It initializes actual private configuration
state: max supported controllers and seven physical ports, all disconnected,
with pressure/sensor settings off. There is no host input/device discovery,
synthetic connection event, pad data response, general configuration service,
or gameplay claim. The state is removed on guest process exit.

Primary ABI: pinned PSL1GHT `ppu/sprx/libio/exports.h` maps ioPadInit to the
NID above; `ppu/include/io/pad.h` identifies the u32 parameter, MAX_PORT_NUM=7,
MAX_PADS=127, off settings 0, and errors 0x80121102/0x80121103.
https://github.com/ps3dev/PSL1GHT/tree/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca
Reference `cellPadInit` initializes max/port settings/reported state, validates
max=0 or >127 after checking existing initialization, and only emits events
for real connected devices. `pad_info::get_max_connect` caps physical ports
at seven.
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellPad.cpp
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellPad.h
https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Io/pad_types.h

This bounded model admits max 1..7; 8..127 remain explicit model limits, not
fabricated invalid-parameter responses. Invalid max 0/>127 is a documented
error. Previously initialized state receives ALREADY_INITIALIZED with no
mutation, even on invalid repeated input. A foreign CPU/address space or
wrong initial TLS owner cannot use this profile. Legacy import routing is
unchanged when disabled.

The unchanged pinned plaintext open rsxtimestamp ELF (separately supplied;
SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4)
naturally calls ioPadInit(7) after 10,741 retired instructions. The real private
initialization succeeds at 10,742; next refused operation is a second
sysMMapperAllocateMemory of 33 MiB, flags 0x400, output 0xd0100724, after
11,093 retired instructions / 65 attempted imported calls. No extra object
or output is committed. Both private stdout and RAMFS log retain the exact
59-byte startup line. No GCM context, accepted RSX publication, physical
frame or game execution was observed.

Run `make test-public-psl1ght-rsxtimestamp-disconnected-pad PSL1GHT_ELF=/path/to/rsxtimestamp.elf`.
The previous `--mapped-ramfs` profile still stops at ioPadInit.
