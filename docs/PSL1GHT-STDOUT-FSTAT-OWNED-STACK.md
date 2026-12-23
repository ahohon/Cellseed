# Owned main-stack stdout FSTAT negative result

Primary pinned RPCS3 [sys_fs_fstat](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_fs.cpp)
(blob d905c68dbce1fede2158f50849ce078004e324c0)
looks up a regular file descriptor before accessing the supplied output
and returns CELL_EBADF for absent descriptors. Its
[sys_fs.h](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_fs.h)
(blob 2c937fb0c84160b60ae4124fe144d9a558ca54a7) specifies descriptor
ID base 3 and CellFsStat size 52, alignment 4. The
[error codes](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/ErrorCodes.h)
(blob 7f6a3892da82898baca83a59bbd9eec66ccd09c9) define CELL_EBADF
0x8001002a.

This is a negative-only extension of the existing rsxtimestamp stdout
fd1 model. It does not open a file, simulate successful fstat, touch
host filesystem, return fabricated stat metadata or alter other
descriptors. Explicit enable_stdout_fstat_owned_stack() requires
the previous existing error profile before startup. It additionally
adopts a different aligned 52-byte wholly backed writable pointer
within the main process's genuine primary stack, with the same
sole main CPU, memory, owned initial TLS, and mapped startup
prerequisites. Existing exact-address opt-in remains unchanged.
No other stack or TLS ownership is widened.

The original open rsxtest.elf (SHA b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b)
genuinely invokes raw809 **decimal**, opcode 0x44000002 PC 0x2acdc,
fd1, output 0xd0100670, at retired 5806. The new bounded model
returns sign-extended 0xffffffff8001002a and leaves all 52 bytes
of the stat object plus 8 adjacent guard bytes unchanged.
The next actual natural rejection is cellGcmSys NID 0x15bae46b
(_cellGcmInitBody), PC 0x1ff0258, retired 7033 / 50 imports:
output 0x10025470, command bytes 0x80000, IO bytes 0x08000000
(128 MiB), address 0x20100000. No GCM context or FIFO publication
has yet been admitted. No graphics, game, FPS or exit claim.

Run make test-public-psl1ght-rsxtest-fstat-stack
RSXTEST_ELF=/path/to/rsxtest.elf. The test verifies both actual
complete 52-byte output and adjacent guards, old address and strict
new-address refusal, nonzero misalignment, stack-end cross, null,
wrong fd, wrong TLS pointer, sparse read-only output, foreign CPU
and lower stack guard. The separate SPURS witness uses the same
production gate at its own actual stack pointer.

The later same-version [128 MiB GCM IO](PSL1GHT-RSXTEST-128M-GCM-IO.md), [first original rsxtest PUT](PSL1GHT-RSXTEST-VIDEO-AVAILABILITY-FIRST-PUT.md) and [SPURS prefix](PSL1GHT-SPURS-PREFIX.md) checkpoints are separate bounded opt-ins; no instance execution or physical frame is claimed.
