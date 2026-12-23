# Actual old padInfo query and naturally built unpublished command buffer

The explicit disconnected-port profile admits sys_io:0x3aaad464 ioPadGetInfo
(old ABI, not padInfo2). Pinned PSL1GHT old structure is 3 u32s, 127 u16 vendor
IDs, 127 u16 product IDs and 127 u8 status values; natural alignment yields
648 bytes including one tail pad byte. The independent reference checks
initialization before NULL, clears sizeof(CellPadInfo), sets configured max,
system_info, and reported connected devices. Here the actual initialized
bounded state is max1..7, all ports disconnected and press/sensor off;
no intercepted input, device or synthetic event. Serialize max as BE32 and
clear all remaining 644 bytes, including padding. Validate the entire aligned
owned main-stack output first. Absent state gets NOT_INITIALIZED
(0x80121104), NULL in initialized state INVALID_PARAMETER (0x80121102);
invalid range or foreign owner/TLS refuses without writing. No host input
or generic output permission is introduced.

Sources:
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/io/pad.h
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/libio/exports.h
- https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellPad.h
- https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellPad.cpp

Direct checks exercise every configured max1..7, repeated query, sentinel
and adjacent guards, null and uninitialized errors, invalid/misaligned
partial ranges, foreign context and disabled route. The unchanged pinned
open rsxtimestamp ELF (separately supplied, SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) naturally
queries padInfo at retired19,715, returns max7/connected0/system_info0,
clears remaining fields with adjacent guards untouched. It proceeds within
its first frame loop and reaches actual gcmSetFlip NID0xdc09357e,
PC0x1ff0398, context0x60000000 and buffer ID0, retired21,887 /109 attempted
import calls. At this boundary the guest itself has built 55 command
words (220 bytes) in live owned IO at 0x1000..0x10dc exclusive;
context current0x201010dc, PUT=GET0x1000, REF0xffffffff.
The observer reads all 55 words directly from live IO backing and checks
them against guest memory. No publication or command execution occurs;
the unhandled flip import modifies no output or registers. Two exact
private log lines retain 119 bytes. No physical frame/game success,
host-input signal, or presentation.

Run `make test-public-psl1ght-rsxtimestamp-pad-info PSL1GHT_ELF=/path/to/rsxtimestamp.elf`.
The previous `--gcm-graphics` profile retains its padInfo boundary.
