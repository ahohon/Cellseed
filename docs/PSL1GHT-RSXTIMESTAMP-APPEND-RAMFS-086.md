# Explicit process-private rsxtimestamp log append file (0.86)

Primary pinned [PSL1GHT sys/file.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/file.h) declares raw801 sysLv2FsOpen(path, oflags, fd*, mode, arg*, argsize) returning s32; raw803 write and raw804 close are separately declared. [lv2/sysfs.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/sysfs.h) gives octal WRONLY=1, CREAT=0100, APPEND=02000, together 0x441. Actual observed mode 0644 and extended args zero.

Explicit pre-start enable_rsxtimestamp_ram_output() extends the mapped startup profile with one exclusively process-private RAMFS file. It requires the established startup profile, sole CPU and memory, active TLS and mapped owned object at runtime. The exact string /dev_hdd0/tmp/rsxtimestamp.log is compared as bounded guest bytes; never resolved against any host filesystem. Only 0x441, mode 0644 and zero extended args are admitted. A validated aligned stack fd output receives model fd 3. Initial file is empty, reopened append mode retains existing virtual bytes. Existing bounded write/close code applies to this file; maximum 1MiB preallocated in the profile and no partial writes on overflow. Other paths, modes, flags, extended operands, concurrent open, non-stack output, unadmitted buffers, and other raw FS calls do not gain permissions. Existing /app_home/output.txt truncate profile remains distinct and default-disabled. No read, seek, native filesystem, host mount or path mapping is implemented.

The unchanged pinned plaintext rsxtimestamp ELF SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4 actually completes raw801 at PC 0x213c0, output 0xd0100950 receives fd3 and signed status CELL_OK. New natural stop: raw834 at PC0x21474 after 4,166 retired /33 imports; same path0x10000020 and mode0x1a4. 1 successful virtual open, 0 writes, 0 closes, 0 bytes. No GCM context, publication, game, frame, FPS or successful process exit.

```
make test-rsxtimestamp-ramfs
make test-public-psl1ght-rsxtimestamp-ramfs PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```

Release direct 128 checks, actual observer 40 checks. External ELF hash-gated and not bundled.
