# Cellseed 0.61: build and release QA

Cellseed is a partial independent PS3 emulator prototype. Commercial games remain unsupported. Python 3.9+ and a C++20 compiler are required for native developer builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler; the scripts do not install tools, download game data, or invoke external ELF files implicitly.

From the source root:

```sh
python3 -B tools/build_061.py --qa --run-qa -j 3
python3 -B tools/build_061.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_061.py
python3 -B tools/package_061.py --out ../delivery-061 --windows-build build-061
python3 -B tools/repository_hygiene.py ../delivery-061/Cellseed-0.61-source.zip --release 61
```

Omit `--windows-build` for source-only packaging. Extract the main archive and **every numbered QA/diagnostic overlay** into the same empty destination, verifying SHA-256 values first. Optional diagnostic observers may be stored in overlays at their original root-level paths. Windows archives are each capped at 20 MiB. Run `Cellseed-QA.exe` without arguments; it creates a fresh log directory, launches only packaged executable and fixture names, and checks documented exact output and exit codes. The initial release retains 770 prior cases plus five independent SPU instruction unit cases (775 total); the subsequent unchanged-version boot checkpoint adds one LWAX exact-output core case (776 registered). New complete output expectations come directly from independently verified checkpoint logs. The broader developer test suite checks compact/sparse image preflight and exact pinned owned startup behavior.

## Optional authentic diagnostics

External public fixtures are not bundled. For historical pinned fixture hashes and exact proof commands, see [BUILD-060](BUILD-060.md), [BUILD-059](BUILD-059.md) and [BUILD-058](BUILD-058.md). Current SPU observers `inspect_public_spu_{orx_079,nand_080,eqv_081,andhi_082,orhi_083}.exe` and corresponding Python proof scripts compare against the two pinned original ALU outputs. See each new SPU instruction checkpoint document. A complete prefix match is not a guest exit.

For the external pinned original plaintext rsxtimestamp ELF (SHA-256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`), `psl1ght_initial_tls_lwmutex.exe` is the explicit observer with `--second`, `--third`, `--recursive`, `--recursive-unlock`, and `--fstat` controls. Each successive profile is opt-in. The initial 0.61 replay of 0.94 stopped at raw syscall 818 with 6,028 retired instructions and 46 imports. Subsequent 0.95–0.102 opt-in controls are `--lseek`, `--final-unlock`, `--tls-second-lock`, `--stdout-fstat-error`, `--lwax`, `--tls-owned-operations`, `--mapped-tty` and `--mapped-ramfs`. The historical `--mapped-ramfs` proof reaches 10,742/61 and 59-byte stdout/log equivalence before the unresolved `ioPadInit` import. Later controls are `--pad-init`, `--extended-mmapper`, `--second-map` and `--gcm-mmapper`. Current GCM model startup reaches 13,731/94, two display descriptors and unsupported `gcmGetLabelAddress(255)`; no FIFO publication or visual frame is produced. The older LWAX refusal is preserved as an explicit pre-instruction observer checkpoint. See [BOOT-CHECKPOINT-061](BOOT-CHECKPOINT-061.md).

[Executable preflight](EXECUTABLE-PREFLIGHT.md) documents image-only validation and the separate explicitly content-pinned 0.82 startup route. The latter is not a general executable loader and preserves the earlier verified observer boundaries. Unsupported signatures, including SCE/SELF-family inputs, remain explicit refusals. The explicitly selected `--sce-header-preflight FILE` route inspects only outer 32-byte metadata and always returns an execution refusal. No copyrighted game data, firmware, SDK, keys, or third-party captured images are packaged. None of these diagnostics establishes gameplay performance.

For the initial 0.61 release, merged Linux Release, all actual public fixture proof replays and seven package unit tests passed. The two semaphore fixture scripts forward the established executable path resolver; targeted native and implied/explicit `.exe` path checks passed with local Linux ELF executables. This does not claim Windows execution. The initial complete native portable Linux QA run passed 775/775, exit code 0, with no failures. The boot checkpoint uses the full native developer suite and focused actual proofs, not a duplicate full portable QA rebuild. Native Windows and public CI validation for 0.61 are not claimed.

## Authentic first guest FIFO / explicit model capture checkpoint

The later `--gcm-label`, `--gcm-graphics`, `--pad-info`, `--sdk-flip`, `--sdk-flip-xrgb-model`, `--sdk-flip-backend-model`, and `--sdk-flip-xrgb-readback` observer options retain the independent progressive proofs. The last three model variants are explicit, not selected by default. See [first actual FIFO/readback](RSXTIMESTAMP-FIRST-ACTUAL-FIFO-READBACK.md) for exact commands and limitations. The developer suite additionally runs the owned XRGB, report, backend-label and readback fixture tests, without the separately supplied ELF. No new portable QA run or Windows package is claimed.

The later same-version sequential guest-buffer checkpoint retains this strict and first-readback proof; see [two-buffer model](RSXTIMESTAMP-XRGB-SEQUENTIAL-FRAMES.md).

The later same-version [repeatable original guest epoch model](RSXTIMESTAMP-XRGB-REPEATABLE-EPOCHS.md) and independent [owned triangle bridge](RSX-OWNED-TRIANGLE-BRIDGE.md) remain explicit opt-ins.

The separately enabled successor [owned texture bridge](RSX-OWNED-TEXTURE-BRIDGE.md) retains the prior triangle rollback semantics and is not an implicit renderer.

The later same-version broader sample startup checkpoint adds explicitly enabled [process32](PSL1GHT-PROCESS32-PRIMARY-PARAMETERS.md), [SPU limits](PSL1GHT-SPURS-EMPTY-PROCESS-SPU-LIMITS.md), [large mapper](PSL1GHT-RSXTEST-LARGE-MAPPER.md), [TLS attrs](PSL1GHT-TLS-READONLY-MUTEX-ATTRIBUTES.md) and [negative stdout fstat](PSL1GHT-STDOUT-FSTAT-OWNED-STACK.md). External fixture ELF files are supplied separately and checksum-pinned.

The independently verified [PPU LBZX core](PPU-LBZX-SPURS-STARTUP.md) advances the original SPURS observer to 7,198 /36 and the next natural raw syscall48 boundary, not a title launch.

The later same-version [128 MiB GCM IO](PSL1GHT-RSXTEST-128M-GCM-IO.md), [first original rsxtest PUT](PSL1GHT-RSXTEST-VIDEO-AVAILABILITY-FIRST-PUT.md) and [SPURS prefix](PSL1GHT-SPURS-PREFIX.md) checkpoints are separate bounded opt-ins; no instance execution or physical frame is claimed.

The later same-version [idle-only barrier](PSL1GHT-RSXTEST-IDLE-BARRIER.md), [bounded FMADD](PPU-FMADD.md), and [untouched SPURS instance observer](SPURS-INSTANCE-BARRIER.md) are separately bounded regressions, not physical frames or SPURS instance support.

The later same-version [FMADDS](PPU-FMADDS.md), explicit [VRSQRTE analytical model](PPU-VRSQRTE-ANALYTICAL-MODEL.md) and independent [SPU image import](PSL1GHT-SPU-IMAGE-REFERENCE.md) remain bounded; no physical frames or SPU execution are claimed.

The later separately enabled [empty SPU group reference](PSL1GHT-SPU-EMPTY-GROUP.md) preserves the prior image-only raw170 refusal and reaches the next natural raw128 without creating an actual thread or queue.

The later explicit [MFOCRF defined-mask model](PPU-MFOCRF-DEFINED-MASK.md) admits only proven immediate consumers of the defined nibble and retains both diagnostics; the previous analytical-only mode still refuses MFOCRF. No unsupported general undefined-bit use or CROR is modeled.

The later same-version [empty event queue](PSL1GHT-SPU-EVENT-QUEUE.md) and [dormant thread](PSL1GHT-SPU-DORMANT-THREAD.md) opt-ins retain these earlier strict and quota controls; no event delivery or SPU execution is claimed.

The later same-version [CROR](PPU-CROR.md), [pad info replay](RSXTEST-PAD-INFO-REPLAY.md), [analytical VREFP](PPU-VREFP-ANALYTICAL-MODEL.md), [signal config](PSL1GHT-SPU-SIGNAL-CONFIG.md) and [event attachment](PSL1GHT-SPU-USER-EVENT-ATTACHMENT.md) checkpoints preserve these prior controls without claiming SPU launch or a new scene.

The later same-version [second actual FIFO](RSXTEST-SECOND-PUT.md), [shade state](RSXTEST-SHADE-METADATA.md), [group start](PSL1GHT-SPU-GROUP-START.md), [ROTMAI](SPU-ROTMAI.md) and [signal wait](PSL1GHT-SPU-SIGNAL-WAIT.md) retain prior strict controls; no second original rsxtest publication or delivered SPU results.

The later same-version [CLGTBI/XSBH](SPU-CLGTBI-XSBH.md), [BRHNZ](SPU-BRHNZ.md), [USER mailbox](PSL1GHT-SPU-USER-EVENT-MAILBOX.md), [SPU exit](PSL1GHT-SPU-THREAD-EXIT.md), and [front-face metadata](RSXTEST-FRONT-FACE-METADATA.md) preserve earlier strict profiles and no second RSX commit or PPU event receive claim.

The later same-version [XRGB descriptor metadata](RSXTEST-XRGB-DESCRIPTOR.md) and [owned immediate PPU FIFO receive](PSL1GHT-SPU-PPU-FIFO-RECEIVE.md) preserve earlier strict profiles; no second RSX commit or invented join.
