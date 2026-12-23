# Cellseed 0.61 boot checkpoint, 0.95–0.102

These are eight sequential verified patches integrated into the existing 0.61 source, not a new numbered release. Scope is the pinned public rsxtimestamp startup only, apart from the architectural LWAX implementation and its independent core test. The existing sparse preflight/startup 0.82 route is not broadened. No proprietary executable, external fixture or cryptographic data is distributed.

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

The independently implemented signed indexed word load LWAX is an architectural instruction, not a pinned software-profile bypass. The direct exact-output case tests 262,144 signed/address/alias vectors, 32,768 reserved patterns, 42 atomic memory faults and 1,114,238 full-state/memory checks. This changes the old 0.98 refusal: the observer explicitly ends *before* executing LWAX to preserve its old milestone, while newer modes perform the instruction and independently verify guest registers and source memory. No fake unsupported reason.

The latest mode checks 1,106,363 cumulative direct and authentic observer assertions. The guest itself writes exactly 59 bytes to private captured stdout and appends the same 59 original bytes in its bounded virtual RAMFS at cursor 59:

```text
rsxtimestamp started (log: /dev_hdd0/tmp/rsxtimestamp.log)
```

The string includes the final LF; the virtual file is not a host filesystem write. Prior `--mapped-tty` retains stdout capture but refuses the mapped log write, and the private file remains empty. No GCM context, accepted publication, flip, input devices, presentation, FPS or successful guest exit exists in this replay. The XRGB uncalibrated clear/report models are not part of this checkpoint.

## Reproduction

```sh
make -j5 all test
make test-public-psl1ght-rsxtimestamp-mapped-ramfs PSL1GHT_ELF=/path/to/pinned/rsxtimestamp.elf
make test-ppu-lwax
python3 -B tools/test_package_061.py
```

The 0.61 packaging/build scripts remain active. The direct LWAX case is registered with a complete exact-output expectation, increasing the portable runner registration from 775 to 776. The original 775-case full portable Linux run belongs to the initial 0.61 release; this checkpoint does not claim another complete portable runner or Windows run. For each primary ABI source, precise permission gate, quota and mutation test, see the eight numbered checkpoint documents (0.95–0.102). No physical PS3 rendering accuracy or commercial-game compatibility is established.
