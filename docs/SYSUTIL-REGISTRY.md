# Explicit sysutil callback registry, delta 0.29

The opt-in `--lv2-cell-page-gcm-sysutil-registry` profile extends the bounded
display-setup model with a real four-slot guest callback registry. Previous
profiles continue to reject the new imports. No callback execution, pending
system-command delivery, host event source, IRQ, flip, or frame is supported.

Primary ABI references:
* [PSL1GHT sysutil.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/sysutil/sysutil.h):
  four slots indexed 0..3, callback receives status, param and opaque
  userdata, registration and removal are distinct calls.
* [PSL1GHT libsysutil exports](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/sprx/libsysutil/exports.h):
  register 9d98afa0 (named sysUtilRegisterCallbackEx in this export list);
  unregister 02ff3c1b; check 189a74da.
* [RPCS3 Cell sysutil implementation](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellSysutil.cpp)
  and [header](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellSysutil.h):
  per-slot replacement, unregister clears, out-of-range slot returns
  CELL_SYSUTIL_ERROR_VALUE=0x8002b102. Event checking is a separate dispatcher;
  do not infer callback delivery from successful registration.

Real registry stores original guest ELFv1 function descriptor pointer and
opaque 32-bit userdata. Registration validates complete aligned 8-byte
descriptor, a file-backed executable callback target according to the
existing imports callback-target check, aligned TOC (not dereferenced),
and bounded 32-bit guest pointer values. No descriptor is called immediately,
no userdata dereference. Null descriptors and unsupported pointer semantics
stop explicitly. Valid registrations replace only the requested slot;
unregister removes it, including already empty slots. No synthetic system
events or CheckCallback OK are asserted. The registry remains available
as process diagnostics after termination.

Tests:
* `make test-sysutil-registry`: generated guest ELF registers 0,3,
  replaces 0, unregisters 3 twice, verifies ABI returns; exit0 with 119
  instructions. CLI diagnostics show slot0 retains descriptor/userdata and
  slot3 is clear. Bad slot returns reference error; five invalid descriptor
  cases stop atomically; CheckCallback is still unsupported. Previous
  display-setup profile stops on RegisterCallback.
* `make test-public-sysutil-registry PRIMITIVES_ELF=/path/to/primitives.ppu.elf`
  is a *diagnostic* using the separate newer FPU PPU core; that CPU code
  is not part of this GCM patch. With the earlier core original primitives
  stops on FCFID, not on this import. With the newer tentative FDIVS core,
  pinned original naturally reaches RegisterCallback at #15423/38 imports;
  registration succeeds for slot0, descriptor 0x300b8 (entry 0x1134c,
  TOC 0x380c8), userdata null, then natural CheckCallback stop at
  #15971/39 imports. No FIFO publication or frame.
