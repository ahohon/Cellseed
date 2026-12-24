# Cellseed 0.61 boot checkpoints, 0.95–0.106

These are twelve sequential verified patches integrated into the existing 0.61 source, not a new numbered release. Scope is the pinned public rsxtimestamp startup, apart from the architectural LWAX implementation and its independent core test and a separate metadata-only outer-header diagnostic. The existing sparse preflight/startup 0.82 route is not broadened. No proprietary executable, external fixture or cryptographic data is distributed.

The unchanged pinned plaintext PSL1GHT rsxtimestamp fixture has SHA-256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`. Its explicit native observer, `psl1ght_initial_tls_lwmutex`, is built once, then invoked with this exact file and each mode; the Make targets verify the input hash. Each mode exercises its independently bounded direct validation and naturally executes the original guest, except the explicitly described historical pre-instruction checkpoint.

| Mode | Retired | Imports | Next boundary |
|---|---:|---:|---|
| no flag | 4680 | 37 | second initial TLS create |
| `--second` | 4816 | 38 | third initial TLS create |
| `--third` | 5001 | 40 | subsequent mapped lock |
| `--recursive` | 5226 | 42 | recursive mapped unlock |
| `--recursive-unlock` | 5320 | 42 | raw 809 fstat |
| `--fstat` | 6028 | 46 | raw 818 seek |
| `--lseek` | 6268 | 48 | mapped final unlock |
| `--final-unlock` | 6494 | 49 | second initial TLS lock |
| `--tls-second-lock` | 6629 | 49 | stdout fstat |
| `--stdout-fstat-error` | 6657 | 49 | explicit pre-LWAX checkpoint (budget, PC 0x2249c) |
| `--lwax` | 8284 | 52 | subsequent initial TLS lock |
| `--tls-owned-operations` | 8403 | 52 | raw 403 mapped TTY |
| `--mapped-tty` | 10585 | 59 | raw 803 mapped private log write |
| `--mapped-ramfs` | 10742 | 61 | unresolved `ioPadInit`, arg 7 |
| `--pad-init` | 11093 | 65 | second private physical allocation |
| `--extended-mmapper` | 11109 | 65 | raw 337 second-object mapping |
| `--second-map` | 12247 | 76 | actual GCM init |
| `--gcm-mmapper` | 13731 | 94 | unresolved `gcmGetLabelAddress(255)` |

The independently implemented signed indexed word load LWAX is an architectural instruction, not a pinned software-profile bypass. The direct exact-output case tests 262,144 signed/address/alias vectors, 32,768 reserved patterns, 42 atomic memory faults and 1,114,238 full-state/memory checks. This changes the old 0.98 refusal: the observer explicitly ends *before* executing LWAX to preserve its old milestone, while newer modes perform the instruction and independently verify guest registers and source memory. No fake unsupported reason.

The earlier 0.102 mapped-RAMFS mode checked 1,106,363 cumulative direct and authentic observer assertions. The guest itself writes exactly 59 bytes to private captured stdout and appends the same 59 original bytes in its bounded virtual RAMFS at cursor 59:

```text
rsxtimestamp started (log: /dev_hdd0/tmp/rsxtimestamp.log)
```

The string includes the final LF; the virtual file is not a host filesystem write. Prior `--mapped-tty` retains stdout capture but refuses the mapped log write, and the private file remains empty. No GCM context, accepted publication, flip, input devices, presentation, FPS or successful guest exit exists in the earlier 0.102 replay. The XRGB uncalibrated clear/report models are not part of this checkpoint.

## Subsequent 0.106 authentic initialization

The new explicitly selected profile maps the already owned second private object into RSX IO and commits actual context/IO and control data. The unchanged guest executes its normal configuration query, chosen virtual video configuration, actual heap operations and two display-buffer registrations at offsets derived from guest allocations. The model exposes no connected pad or real IRQ thread. The context output is `0x60000000`, begin/current `0x20101000`, end `0x20107ffc`, callback OPD `0x1ff1440`, PUT/GET `0x1000`, REF `0xffffffff`, 32 MiB IO, 249 MiB local model. Both 1280×720 display descriptors have pitch5120; these are not visual frames. Every guest offset-table entry is verified. Next stop at actual `gcmGetLabelAddress(255)` is 13,731/94; no FIFO publication, renderer result, frame, presentation, physical fidelity or game/FPS claim. The startup stdout and private RAMFS remain byte-identical.

The independently verified 0.106 observer records 1,114,707 direct checks, 1,118,882 cumulative checks on the latest mode, and preserves the 0.105 boundary. See [GCM stage 0.106](PSL1GHT-RSXTIMESTAMP-GCM-MMAPPER-106.md).

The separate metadata-only outer-header route is described in [Executable preflight](EXECUTABLE-PREFLIGHT.md). It inspects only a fixed 32-byte prefix of regular input, never follows offsets, loads executable data, interprets protection state or starts a guest. Synthetic inert specimens exercise its bounds and zero-execution invariant; no game files are used.

## Reproduction

```sh
make -j5 all test
make test-public-psl1ght-rsxtimestamp-gcm-mmapper PSL1GHT_ELF=/path/to/pinned/rsxtimestamp.elf
make test-public-psl1ght-rsxtimestamp-mapped-ramfs PSL1GHT_ELF=/path/to/pinned/rsxtimestamp.elf
make test-ppu-lwax
python3 -B tools/test_package_061.py
```

Merged Linux Release `make all test` passed, including all 15 native LV2 CLI methods and the metadata-only synthetic header suite. All 18 authentic RSX startup observer modes passed, and the original ALU 55,293 records / 3,491,880 bytes, semaphore 2,072/2,072 bytes, image-only preflight and pinned 0.82 startup boundary were reproduced exactly. The 0.61 packaging/build scripts remain active. The direct LWAX case is registered with a complete exact-output expectation, increasing the portable runner registration from 775 to 776. The original 775-case full portable Linux run belongs to the initial 0.61 release; this checkpoint does not claim another complete portable runner or Windows run. For each primary ABI source, precise permission gate, quota and mutation test, see the twelve numbered checkpoint documents (0.95–0.106). No physical PS3 rendering accuracy or commercial-game compatibility is established.

## Subsequent authentic FIFO boundary and model-only readback

This later checkpoint extends the unchanged external plaintext guest through label query, graphics handler, old padInfo and real SDK flip enqueue to original CPU PUT. The first accepted model publication and host capture are documented in [first public FIFO readback](RSXTIMESTAMP-FIRST-ACTUAL-FIFO-READBACK.md). Historical 0.106 and intermediate refusals remain selectable; strict mode refuses QUERY_GET. No physical or commercial-game result is claimed.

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
