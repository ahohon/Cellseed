# Original rsxtest: bounded 128 MiB IO and first GCM segment

The earlier explicit large mapper quota can back more than the legacy
64 MiB second-object reverse namespace. The new fixed reverse namespace
uses at most 160 one-MiB slots, matching the finite selected quota.
Old extended 64 MiB and ordinary heap paths remain bounded by their
original limits. The whole aligned candidate span must fit the live
owned second mapper allocation and its selected reverse namespace.
The GCM initializer explicitly rejects IO sizes beyond the existing
256 MiB modeled IO aperture before any device allocation. The two
direction mapping remains transactional and uses actual guest memory,
not a new synthetic FIFO. No new IRQ, vblank, physical display or
multi-segment callback behavior is modeled.

Primary pinned [RPCS3 CellGcm init reference](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp)
(blob 92fd2afc0827976a2d88f58daadee14d63a6cfd5) maps the specified IO
extent to offset zero, declares a number of 32 KiB command fragments
from command size, initializes GET and PUT to 0x1000 and sets first
context BEGIN=IO EA+0x1000, END=IO EA+0x7ffc. The existing bounded
first-segment implementation has these semantics regardless of
additional valid command fragments; later callback remains a stop.
The normal 256 MiB aperture and one-MiB alignment constrain mapping.
The model's existing fixed 0x0f900000 local memory extent is retained,
not represented as a physical measurement of this SDK version.

The unchanged original open PSL1GHT rsxtest.elf (SHA-256
b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b)
now naturally enters the supported GCM init at retired 7033:
NID15bae46b, output 0x10025470, command bytes 0x80000, IO bytes
0x08000000, live backed EA 0x20100000. All 128 forward/reverse IO
slots map and agree with actual guest memory and complete guest offset
tables. The actual context descriptor and guest callback, GET=PUT=0x1000,
REF=0xffffffff, local backing and original output pointer are verified.
No FIFO publication has been accepted. The next genuine unsupported
import is NID a322db75 in cellSysutil (videoGetResolutionAvailability),
PC 0x1ff0c98, retired 7296 / 53 imports. No frame or gameplay is produced.

Run make test-public-psl1ght-rsxtest-gcm-io
RSXTEST_ELF=/path/to/rsxtest.elf. The test verifies unchanged actual
guest and independent test-instance mutations for zero/short/misaligned
command and IO lengths, backing boundary, high/wrong/alignment addresses,
out-of-aperture and invalid output pointers. Two alternate valid
extents (64 MiB and shifted full 128 MiB) confirm no hardcoded success.
The tests validate complete forward/reverse tables, first and last
word of each mapped slot, output guards, GET/PUT/REF and rollback.
Old rsxtimestamp 32 MiB mapper profile remains independently verified.
