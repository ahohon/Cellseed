# Cellseed

**Experimental PlayStation 3 emulator prototype in C++20.** Cellseed is an independent project exploring the Cell Broadband Engine, PS3 guest software compatibility and RSX graphics emulation. It is not a fork of another emulator.

> **Development status: 0.61 — research prototype.** Commercial games are not supported. God of War III has not booted in Cellseed, and no gameplay FPS has been measured.

## What works today

- Partial PPU interpreter, including integer, floating-point and VMX instructions, and partial SPU instruction and local-store/DMA emulation.
- Loading supported unencrypted guest ELF programs, bounded guest memory allocation, selected LV2 and library imports, a guest RAM filesystem, and TTY capture.
- Experimental GCM/RSX context setup, mapped FIFO commands, display-buffer registration and callback tracking. Unsupported operations stop explicitly rather than reporting fake success.
- Independent CPU rasterization and Vulkan graphics reference tests for selected vertex and fragment instructions, textures, depth and clipping.
- A Windows launcher and native QA suite for supported diagnostics.

## New in 0.61

- Independently verified SPU ORX, NAND, EQV, ANDHI and ORHI instructions, with exact alias, lane and reserved-encoding checks. In the merged Release replay of the latest original ALU checkpoint, 55,293 records / 3,491,880 bytes matched both reference streams exactly at 8,389,708 retired instructions; the next natural unsupported instruction was opcode `0x45404102` at PC `0x77e4`. The bounded output caps and earlier observer replay boundaries remain intact.
- The independent pinned rsxtimestamp plaintext startup diagnostic now covers the second and third initial TLS mutex, recursive mapped lock and unlock, and virtual file metadata. The merged replay of 0.94 reached 6,028 guest instructions / 46 imports, then refused raw syscall 818; no GCM context or publication was created.
- Image-only compact and sparse CELL_LV2 preflight and an explicit, content-pinned 0.82 sparse startup diagnostic. The preflight retires zero instructions; startup runs only the two pinned open plaintext fixtures with an explicit bounded profile. For the public rsxtimestamp fixture, the 0.82 route deliberately retains its 1,535-instruction / 11-import raw-337 stop. The later independent observer is separate and is not selected silently. SELF remains unsupported.
- Release archive packaging retains the verified deterministic size-capped Windows partitioning; optional observers can move to numbered overlays while essential applications stay in the main archive. No games, external captures, firmware, SDK or keys ship with the project.
- Merged Linux Release, 775/775 portable native Linux QA cases, 7/7 package tests, original ALU/semaphore/rsxtimestamp proofs and both image preflight and pinned-startup controls passed. Native Windows and public CI validation for 0.61 are not claimed. No commercial games have booted and no gameplay FPS is claimed.

## 0.60 checkpoint

- Independent ALU checkpoint adds MPYHHAU, AHI and SFHI with exact lane/alias/atomic-refusal tests; a bounded signed decimal SPU printf event format. Original ALU now matches 52,983 records / 3,356,640 bytes exactly against both independent references at 8,095,039 retired instructions; the next ORX opcode is refused. Earlier protected output caps and replay profiles remain intact.
- A bounded, explicit final detached semaphore waiter and third joinable poster profile reproduces the original public semaphore reference output byte-for-byte (2,072/2,072 bytes at 195,399 retired); raw syscall 988 remains a hard stop, not successful guest-process exit.
- The explicit sparse PSL1GHT diagnostic advances through an owned 1 MiB mapping, a mapped lightweight mutex, PPU MCRF, private append-only RAMFS and virtual chmod, a mapped uncontended lock and an initial-TLS mutex create. Original rsxtimestamp reaches 4,680 retired guest instructions and 37 imports; a second TLS mutex is still unsupported. Actual GCM context and frame submission remain unimplemented for this application.
- Independent fragment reference advances through admitted MUL, partial half MUL and ADD; the ninth natural MAD is explicitly refused where fused/unfused models differ. Prior taint, admission gates, and strict-prefix semantics remain unchanged.
- Executable preflight identifies the SCE/SELF-family signature and refuses the unsupported format before execution, distinguishing truncated/unknown input from plaintext ELF. It does not interpret the container or extract/decrypt anything. [Executable preflight](docs/EXECUTABLE-PREFLIGHT.md).
- Integrated Linux Release, all 770/770 portable native Linux QA cases and 5/5 package tests passed. The merged original ALU, semaphore and rsxtimestamp diagnostics passed; independently targeted ASan/UBSan checks passed for the new components. Windows cross-build, native execution and public CI are tracked separately.
- None of these diagnostics loads encrypted SELF containers, runs commercial games, or establishes gameplay performance.

## 0.59 checkpoint

- Strict MPYHHA and MPYHHU instruction semantics and a separately bounded 4 MiB cumulative SPU printf observer, preserving earlier caps and explicit historical replays. Original unchanged ALU advances to 41,454 records /2,631,006 exact bytes against both modern and historical references; all 9,261 MPYHHA records and 441 actual MPYHHU witnesses. Natural next unsupported MPYHHAU, no successful process exit.
- Two actual main-created joinable semaphore posters, fresh-ID reuse and real virtual sleep/post/wake/join. Original semaphore reproduces 2,043/2,072 bytes exactly at 190,800 retired, all three original detached waiters and both poster contexts actually reaped, virtual clock 6,000,001us. Natural next detached creation refused; final 29 bytes not generated.
- Explicit sparse spinlock unlock and validated initial TLS, and a separate quota-charged 1MiB physical memory object with private backing. Actual unchanged official PSL1GHT rsxtimestamp progresses to 1,535 retired/11 imports, real TLS, initialization/lock/release and virtual reservation intact. Next actual raw337 sysMMapperSearchAndMap remains refused; no guest virtual access to the object, GCM context or rendered frame.
- Actual contiguous MAD/FRC reference window and genuine first three static4 instructions/literals from an entirely undefined initial register bank. Explicit experimental analytic SIN model is uncalibrated (verified prefix stays three); actual fifth MAD admitted only for 8,000/66,049 input pairs with independently verified fused/unfused agreement. 58,049 pairs refused, measured GPU divergences retained; no physical PS3 precision claim or complete shader/render.
- Integrated Linux Release and 733/733 native portable QA passed, 46 new cases; fresh original ALU/semaphore/rsxtimestamp proofs and Vulkan reference tests passed. Package tests 5/5 after repository hygiene. Native Windows QA 733/733 and GitHub Linux/Windows CI both passed for 0.59.

## New in 0.58

- Separate bounded 2 MiB cumulative SPU printf observer, strict MPYS and MPYHH integer operations. Original unmodified ALU produces 31,752 complete records /2,012,283 exact bytes against both modern and historic public references; 441 actual MPYHH and 441 MPYS witnesses. Natural next unsupported MPYHHA remains refused. Previous caps and historical prefix proofs preserved.
- Explicit two- and three-detached semaphore profiles with independent live waits, genuine fresh IDs, finite virtual timeout and atomic lifetime/alias checks. Original semaphore still emits exact 1,841/2,072 bytes but advances to 178,641 retired with three actual detached waits (two indefinite and one 900s virtual deadline); next joinable poster refused.
- New explicit sparse static-image loader for a modern, independently built official PSL1GHT rsxtimestamp plaintext ELF. High non-executable RO/RW segments and zero-file TLS template validation, separate bounded mapping, strict original loader preserved. Actual guest progresses through 376 retired/4 imports, two genuine spinlock initializations, a 256 MiB virtual address reservation without physical backing, and one explicitly modeled uncontended lock. Actual next unlock remains refused. No GCM context or rendered frame.
- Reference shader MAX, FLR, adjacent FRC pair and MAD exact-domain support; independently isolated actual static3/static4 witnesses and full intermediate register-bank tests. Three MAD paths (production/fused/noncontracted) agree within proven exact domain. No live RSX or complete shader claim.
- Integrated Linux Release and 687/687 portable Linux QA passed, 48 new standalone cases, package tests 5/5, merged original ALU/semaphore/rsxtimestamp and MAX/FLR/MAD/FRC-pair Vulkan proofs. Independently targeted ASan/UBSan passed. Native Windows QA 687/687, all eleven diagnostics and both GitHub Actions passed at `0dd6cca`.

## New in 0.57

- Bounded host-owned SPU printf draining with an explicit 1 MiB cumulative cap (prior 8/64/256 KiB sinks remain unchanged). Strict SFH and SFX and a separately opt-in observed SFX carry-LSB-only policy. Original untouched ALU advances to 16,521 output records, 1,048,524 exact bytes against both modern and historical references; strict SFX stops at 11,027 records/696,908 bytes on reserved carry bits. Actual SFX 5,497 instructions, 4,973 reserved-input witnesses. The FPU drain proof covers all 16,490 concrete reference records /1,048,100 bytes; seven missing reference records remain explicitly unverified. No universal reserved-input behaviour or guest exit claim.
- Explicit bounded semaphore profiles implement validated object count, waiter ordering, post, timeout, real join and safe fresh-ID slot reuse, then first detached worker after two real joins. Original unchanged semaphore test now reproduces 1,841/2,072 reference TTY bytes at 178,454 retired, first actual detached worker pending semaphore wait, next creation refused. Old event-flag output remains exact but actual raw syscall 988 remains unsupported.
- Static1 original first live FIFO capture independently validates all 45 packets and source VP/FP/vertices, without executing tiles. Separate explicitly enabled metadata prefix advances GET from 0x1000 to 0x1124, 23 state packets /50 writes /42 registers, preserving memory and REF, then refuses actual CLEAR_SURFACE method 0x1d94 while compressed depth remains unsupported. No renderer or publication claim.
- Separate bounded offscreen reference for the original static1 capture: six VP results (72 words), 4096 exact-half pixels and 921600 logical D24 depth samples; not live RSX. Public expected PNG center comparison retains 32 mismatches of 512 eligible samples (maximum channel delta 1). New FRC and MIN reference instructions from original static4 shader: exact Vulkan probes and 20,520 raw binary32 words per operation, bounded domains only; no full shader or PS3 hardware fidelity claim.
- Integrated Linux Release and 639/639 portable Linux QA passed; 43 new standalone cases, package tests 5/5, prior original event and experimental two-frame regressions, merged real semaphore/SPU/static1 and Vulkan FRC/MIN/capture proofs. Independently targeted ASan/UBSan passed. Native Windows QA 639/639, all nine diagnostics and both GitHub Actions passed at `57c9e10`.

## New in 0.56

- Explicit two-frame experimental headless profile: two original FIFO publications, real double-buffer A0/A1, 28 actual draws and 30 FIFO commits; first actual flip releases mapped label and second actual guest semaphore acquire reads zero, then original FLIP id1 and host latch. Actual guest second DONE at 26,878 retired /52 imports, GET0x1ab8. Both 1280x720 front images contain identical 182,663 lit pixels because the original sample repeats the scene, rendered separately. Per-buffer quality taint0x400 persists, verified host-reference prefix10; 178,053,113 independent A/Z/front/quality checks across 8 normal scenarios. Third actual publication is refused. No physical PS3 fidelity or present/FPS claim.
- Explicit final joinable worker and bounded multiwait lwmutex with actual owner/scheduling and atomic timeout/alias refusals. Original unmodified public event-flag homebrew now reproduces all 2,790/2,790 reference TTY bytes exactly at 251,991 retired; 11 real exits, 2 joins, 4 real detached reaps, five original zombies retained. Natural unsupported raw syscall 988 in the guest exit path remains refused; no fake guest process exit.
- Explicit negative signaling QNaN policy preserves all prior profiles; 528,794 independent full-state vectors. New separate fixed 256 KiB output sink retains previous 8/64 KiB caps. Original ALU 4,164 calls /262,086 exact bytes, FPU 4,209 calls /262,116 exact bytes against both modern and historical public references, genuine next record capacity refusal, no full guest execution.
- Real static1 with explicit compressed-depth metadata-only gate progresses through two tile records and actual flip-handler descriptor registration without invocation. Original guest now attempts publication of 636 FIFO bytes (159 words, 45 packets) at 54,125 retired/133 imports; actual VP96/FP48 bytes match original shader containers and six guest vertices/16 matrix constants captured. GET remains 0x1000 and accepted_publications=0 because execution is refused. No tiled-memory render or fake callback.
- Integrated Linux Release and 596/596 portable Linux QA passed, including 30 new standalone cases; merged original CPU and two-frame graphics proofs and independently focused ASan/UBSan passed. Native Windows QA 596/596 and all eight diagnostics passed; initial Linux CI passed at `39bfc1a`. The test-harness-only Windows executable-path fix passed native 9 modes/25,366 checks and both GitHub Actions at `3891d2a`.

## New in 0.55

- First actual experimental headless flip from the unchanged public primitives homebrew: all14 actual draw scopes and the original flip-id0 FIFO command consumed (GET=PUT 0x1554), 1280x720 latched front, 182,663 lit pixels. The guest observes WAITING, explicit host latch copies the mapped display backing, a narrowly modeled virtual 300us wait completes, and the next actual guest query observes DONE after 22,681 retired/46 imports. Immediate-latch schedule also independently gives DONE. Front and surface carry sticky uncalibrated ideal-smooth mask 0x400, verified prefix10. 11 normal scenarios /210,311,145 byte/state/quality/status checks; focused ASan/UBSan 6 cases /127,365,510 checks passed. The actual guest then produces another PUT0x1ab8; bounded one-shot profile refuses the second publication at IO0x1554 method0x324, 22,813 retired/50 imports, preserving first front. No physical display timing or FPS. A separate static viewer displayed the SHA-verified latched image on Windows and closed normally; it is not a live emulator presentation.
- Bounded detached worker reuse and separate additional guarded slots progressively admit four actual fresh IDs, preserve five original joinable zombies, and verify actual mutex ownership, wake, flags, reap and stale IDs. Owned direct checks 18,106 +19,843 +45,544 +39,785; original public event flag stops at 242,433 retired with 2,535/2,790 exact TTY bytes, two actual pending flag waits and one mutex waiter. Next actual joinable cancellation request refused. No fabricated exit.
- Strict ADDX and explicit observed carry-LSB-only experimental policy with 34,208 vectors per profile; original ALU advances to 1,092 calls/65,478 exact bytes against both modern and historical PS3-derived public references, true 64 KiB cap refusal. Strict path remains 884 calls/52,166 exact bytes at reserved-input refusal. New explicit negative payload/sign-only canonical QNaN FESD models with 346,652 and 91,835 vectors; actual FPU 549 calls/32,391 exact bytes, natural negative signaling NaN refused. Historical and current references match; no physical FPSCR or universal reserved behavior claim.
- Real static1 tiled pitch query, uncompressed tile metadata setup and bound-state registration: 196,650 +581 +140 direct checks. Unmodified ELF reaches 30,451 retired/84 imports; exact first local tile is bound, next actual compression enum9 remains refused. Context exists, FIFO still empty. No actual tiled memory interpretation or render claim.
- Integrated Linux Release, 566/566 standalone Linux QA, merged actual headless and CPU/SPU/static1 original proofs, and independent targeted ASan/UBSan passed. Native Windows QA 566/566, all seven original/owned diagnostics and both GitHub Actions passed at `7f54769`.

## New in 0.54

- Exact-only original graphics still stops at the tenth BACK FILL polygon (156,155 lit pixels). Separate explicit experimental ideal-smooth policy consumes all 14 original draw scopes in order, 182,663 cumulative lit pixels, GET 0x1544 and PUT 0x1554; next real flip method 0xfeac refused; 246,551,895 exact byte/quality model checks. Quality tracking records ten verified host-reference draws, uncalibrated smooth scope ordinal 10 (mask 0x400), and sticky surface taint through later exact callbacks. Independent ideal rational-model pixels match the implementation, but physical public smooth reference differs (3,840/9,404 exact RGB in the 720x480 witness). No complete frame or flip, and no physical PS3 fidelity claim.
- Explicit callback-free thread-exit wrapper releases guest TLS and permits real child exits. New zombie-preserving master exit profile keeps five original joinable zombies, releases only real joined master resources; 11 wrapper modes /9,464 checks and 10 zombie modes /14,288 checks. The unchanged public event flag homebrew reaches 241,811 instructions, 2,535/2,790 exact TTY bytes, actual master join and five retained child zombies; next detached create refused. No fabricated join or process exit.
- Explicit architecture-permitted FESD default-QNaN policies (positive payload then positive signaling) preserve strict default, 164,510 and 246,173 independent full-state vectors. New explicitly attached 64 KiB bounded printf sink retains default 8 KiB. Actual ALU reaches 882 calls /52,038 exact bytes before unsupported ADDX; FPU 460 calls /27,140 exact bytes before unsupported negative QNaN; no guest completion or physical FPSCR measurement.
- Actual unmodified static1 graphics-homebrew opt-in process parameter/64 KiB NX stack profile identifies the true 18 MiB allocation blocker. Explicit bounded 32 MiB user arena resolves it with 22,133 tests, preserving ordinary 4 MiB limit. Actual GCM initialization succeeds, explicit GCM debug level and video queries are processed (77 owned checks); current natural stop tiled pitch query at 4,069 retired /27 imports, real context exists, FIFO remains empty.
- Full original exact-only normal suite: 336,666,834 A/Z/quality checks across 39 runs. Experimental normal suite: 246,551,895 checks across 16 runs; focused ASan/UBSan 6 cases/95,220,765 checks passed. Integrated Linux Release, 492/492 Linux QA, merged CPU and reference proofs and independent targeted ASan/UBSan passed. Native Windows QA 492/492, all seven diagnostics and both GitHub Actions passed at `744aa61`.

## New in 0.53

- Tenth actual original BACK FILL POLYGON prefix commits, 156,155 cumulative lit pixels, GET 0x13e8, PUT 0x1554, REF unchanged, 18,579 guest instructions and 43 imports; 336,660,168 exact checks in the merged build. Exact-only mode stops at the original SMOOTH POLYGON; no flip or frame.
- Seven bounded real PPU contexts, multiwait and virtual sleep; 19 owned modes and 25,725 direct checks. STWX adds 393,216 full-state vectors (131,072 accepted and 262,144 rejected) and 144 QEMU differential states. The older 176,739-instruction seven-context observation is preserved as an explicit retirement-budget replay. The real original advances to 181,981 retired, 1,917/2,790 exact TTY bytes (+36), three real event wakeups and next unhandled thread-exit import. No fake process exit.
- Explicit owned SPU printf event service validates actual port1 secure event and local-store records, bounded formatting and response, never consumes reference text. Original ALU/FPU each first produce 59 exact bytes. Sequential observer: ALU 138 complete calls / 8,142 exact bytes and atomic sink-cap refusal at 18,508 retired; FPU 18 calls / 1,062 exact bytes, natural unsupported FESD at 2,601 retired. No complete guest test, actual PPE runtime or game.
- General fragment reference: exact-grid DP3, 80/80 CPU/Vulkan pixels, 65,536 swizzles and 16,384 signed grid values. First entire unchanged public static1 48-byte FP microcode executes in the bounded offscreen reference: 16/16 original-shaped pixels, 64/64 total across variants. CPU/Vulkan exact within proven binary16 domain. Public physical PNG center-model mismatch 32/512 retained. Separate unchanged static1 VP (96 bytes) and FP (48 bytes) pair: 180/180 CPU VP words, 80/80 paired CPU/Vulkan pixels and 48/48 COL0 diagnostic. Authored bounded offscreen geometry/state, no full guest ELF frame.
- Integrated Linux Release, 460/460 standalone Linux QA, ten primitive CPU/Vulkan references, the full ten-prefix original graphics proof, actual PPU/SPU observers and complete static1 paired shader reference passed; Independent targeted ASan/UBSan passed, including graphics focused subset 16 runs / 151,439,174 checks (full controls in normal Release). Native Windows QA 460/460, all original diagnostics and both GitHub Actions passed at `e5a7e9d`. Separate RTX 4070 native Vulkan test passed 256/256 GPU pixels including the unchanged public static1 shader pair.

## New in 0.52

- Ninth actual original QUADS prefix commits: 131,275 cumulative lit pixels, GET 0x13b8, PUT 0x1554, REF unchanged, 18,578 guest instructions and 43 imports; 266,006,064 exact checks. The next POLYGON is explicitly refused. No full frame or flip.
- Separate actual BACK FILL polygon reference: 24,880 lit pixels, exact full RGBA and depth model, distinct from the live guest prefix.
- Opt-in sixth real PPU context and bounded FIFO/priority event multiwait. Sixteen owned modes, 18,438 direct checks, atomic set/cancel refusals. Original public event-flag homebrew: 176,612 retired, five actual creates, two same-object waiters and one pending sleep; 1,881/2,790 exact TTY bytes retained. Next sibling request refused, no guest exit.
- Bounded FESD: 34,838 independent full-state vectors, original strict FPU reaches 254. Explicit interrupt mailbox WRCH30 supports queue, M status/mask and W1C with explicit host drain, 5/5 lifecycle groups and 16,384 oracle operations. Authentic host-attached ALU/FPU observers reach 186/277 retired and actually wait on RDCH29 with no response, delivery, guest output or exit.
- Separate D8R8G8B8 reference, 131,072 raw packed words, 96 samples and 48 guest TEX/MOV shader pixels exact in independent CPU/Vulkan tests, including dummy-byte invariance. Bounded texture support is not live general RSX support.
- Integrated Linux Release, 430/430 standalone Linux QA, ten original primitive CPU/Vulkan references, the full nine-prefix original observer, and actual PPU/SPU original observers passed. Independent targeted ASan/UBSan for each new subsystem passed (graphics subset: 14 runs, 124,386,106 checks; full controls in normal Release). Native Windows QA 430/430, all three original diagnostics and both GitHub Actions passed at `cf12bbf`. No commercial game launch or FPS.

## New in 0.51

- Eighth actual original QUAD_STRIP prefix commits: 110,539 cumulative lit pixels, GET 0x1390, PUT 0x1554, REF unchanged, 18,578 retired instructions and 43 imports; 208,980,591 exact checks. The ninth QUADS is not yet accepted. No full frame or flip.
- Separate actual QUADS reference: 20,736 lit pixels, full color and depth agreement, alternate diagonal and reversed order explicitly distinguished.
- Explicit bounded fifth PPU context and finite virtual sleep. Twenty owned modes, 27,803 direct checks. Original public event-flag homebrew retains 1,881/2,790 exact TTY bytes, 176,528 retired instructions, four actual creates, one genuine pending timer. Next sibling request refused; no guest exit.
- Explicit bounded SPU DSYNC with actual mailbox drain; original ALU reaches 185 retired, next WRCH30. Canonical positive QNaN FRDS narrowing with 10,198 independent vectors; authentic FPU reaches 225, next FESD.
- Separate experimental RGB565 and D1R5G5B5 texture/fragment references: all 65,536 packed codes per format, 48 sample checks and 48 guest TEX/MOV reference pixels each, CPU/Vulkan exact; packed arithmetic remains refused. These are isolated reference tests, not live general RSX support.
- Integrated Linux Release, original eight-prefix and fifth-context proofs, focused CPU and Vulkan texture targets passed. Native Windows QA 408/408, both original observers and both GitHub Actions passed at `5dabd25`. Integrated targeted ASan/UBSan passed (graphics subset). No commercial game launch or FPS.

## New in 0.50

- Seventh actual original TRIANGLE_FAN prefix commits: 78,283 cumulative lit pixels, GET 0x1368, PUT 0x1554, REF unchanged, 18,577 retired guest instructions and 43 import calls; 159,941,215 exact checks. The eighth QUAD_STRIP is not yet accepted. No full frame or flip.
- Separate actual QUAD_STRIP reference: 32,256 unique lit pixels, exact full CPU/Vulkan RGBA and independent depth, 9,216 suppressed equal-depth conflicts. Alternative diagonal produces 32,237 mismatched RGBA pixels despite equal coverage.
- New explicit bounded four-context PPU profile: main, master and two nested siblings with separate TLS/stack mappings, parent-indexed join and ownership. Fourteen owned ELF cases and 7,717 direct checks. Original public event-flag homebrew retains 1,881/2,790 exact TTY bytes, now 176,441 retired (main 175,326, master 1,001, first sibling 76, second 38), three actual creates; next sibling request is refused. No successful process exit.
- Explicit host-owned outbound SPU mailbox (WRCH28, RCHCNT28, true pending word and host drain). Five lifecycle groups and 16,384 FIFO checks. Authentic explicit-host ALU observer reaches 184, pending real word 0x0003ccb0 drained explicitly, then unsupported DSYNC. Bounded DFM infinity-times-zero returns positive default QNaN and INV; 20,072 independent full-state vectors. Original FPU reaches 86, next FRDS QNaN unsupported. No fake host response or guest exit.
- Integrated Linux Release, nine independent Vulkan/CPU reference targets, the seven-prefix original graphics and actual sibling PPU observers, 381/381 standalone Linux QA, Windows x64 cross-build and deterministic package verification passed. Separate targeted ASan/UBSan for each new subsystem passed; integrated targeted ASan/UBSan passed; native Windows 381/381 and both original observers passed. Both GitHub Actions passed at `35d5782`. No game frame or measured gameplay FPS.

## New in 0.49

- Sixth actual original TRIANGLE_STRIP prefix commits: 49,523 cumulative lit pixels, GET 0x1340, PUT 0x1554, REF unchanged, 18,577 retired guest instructions and 43 import calls; 113,120,672 exact checks. The seventh TRIANGLE_FAN command is not yet accepted. No full frame or flip.
- Separate actual TRIANGLE_FAN reference: 28,760 unique lit pixels, exact full CPU/Vulkan RGBA and independent depth, one degenerate triangle and 19,624 suppressed equal-depth overlaps.
- New explicit bounded nested PPU thread profile: three genuine contexts and parent-specific join, isolated stack/TLS/guard, actual exit and reaping. 15 owned ELF cases and 6,310 direct checks. Original public event-flag homebrew retains 1,881/2,790 exact TTY bytes, now 176,327 retired (main 175,326, master 963, nested 38), two actual creates; the next sibling create is refused. No successful process exit.
- Explicit host-owned bounded inbound SPU mailbox (RCHCNT/RDCH, true queue and wait/resume). Four lifecycle groups and 16,384 FIFO checks; strict provider-free CLI remains stopped after 163, separate explicit empty mailbox observer reaches 183 before unsupported WRCH28, with no host response/injected data. FRDS exact finite/zero/infinity narrowing with 23,582 independent vectors takes original FPU to 85 instructions before unsupported DFM infinity-times-zero.
- Integrated Linux Release, eight independent Vulkan/CPU reference targets, the six-prefix original observer and actual nested PPU observer, 361/361 standalone Linux QA, Windows x64 cross-build and deterministic package verification passed. Separate targeted ASan/UBSan for each new subsystem passed; native Windows QA passed 361/361, six-prefix original proof and actual nested PPU proof both exit 0. Both GitHub Actions passed at `9ca6257`; integrated targeted ASan/UBSan passed. No game frame or measured gameplay FPS.

## New in 0.48

- Fifth actual original TRIANGLES prefix commits: 17,267 cumulative lit pixels, GET 0x1318, PUT 0x1554, REF unchanged, 18,576 retired guest instructions and 43 import calls; 74,057,519 exact checks. The sixth TRIANGLE_STRIP command is not yet accepted. No full frame or flip.
- Separate actual TRIANGLE_STRIP reference: 32,256 unique lit pixels, exact full CPU/Vulkan RGBA and independent depth, 9,216 suppressed equal-depth conflicts and 14 atomic invalid cases.
- Explicit opt-in owner-aware lwmutex and event synchronization for the real one-worker PPU pair. Fourteen owned ELF cases and 7,553 direct checks; default profiles preserved. The unchanged original public event-flag homebrew produced 1,881/2,790 exact TTY bytes, 18 more than the previous 1,863, emitted by the actual worker. 176,251 guest instructions (main 175,326, worker 925), one create, a real blocked join; nested thread creation is the next explicit stop, not successful exit.
- Bounded SPU DFM normal/zero nearest-even multiplication with independently verified overflow/FPSCR. 23,576 exact full-state two-slice vectors. The unchanged original FPU advances to 68 instructions, ALU remains stopped at 163 on unsupported mailbox count. No successful guest completion.
- Integrated Linux Release, targeted ASan/UBSan, seven independent Vulkan/CPU targets, 340/340 Linux and Windows QA passed. Native Windows five-prefix original observer (74,057,519 checks) and actual event-flag original proof (1,881/2,790 bytes) passed. Both GitHub Actions passed at `97d0da6`.

## New in 0.47

- Fourth original smooth LINE_LOOP now commits: 3,443 cumulative lit pixels, GET 0x12e8, PUT 0x1554, REF unchanged, 18,576 retired guest instructions and 43 import calls; 37,029,771 exact checks. The fifth TRIANGLES command is not yet accepted. No full frame or flip.
- Separate actual TRIANGLES scope reference: 13,824 lit pixels, exact full CPU/Vulkan RGBA and independent depth, 12 atomic invalid cases.
- Explicit opt-in one-worker event flag queues: real block, wake, cancel, timeout, dual waiters and virtual time. Fifteen owned ELF cases and 5,175 direct checks; default profiles preserved, original event-flag fixture progress not claimed.
- SPU AH and BISL, checked independently across full state and reserved controls. Original public ALU/FPU now reach 163/67 instructions before natural unsupported stops; no complete guest execution.
- Integrated Linux Release, targeted ASan/UBSan, six independent Vulkan/CPU reference targets, the four-prefix original observer, 321/321 standalone Linux QA, Windows x64 cross-build and deterministic package verification passed. Native Windows QA passed 321/321 and original observer exit 0. A Windows MSYS2 path separator mismatch in test-only file isolation checks was corrected without changing runtime behavior; Both GitHub Actions passed after the correction at `765becc`. No game frame or gameplay FPS.

## New in 0.46

- The next actual wide LINE_STRIP now commits in the original guest's A/Z buffer: 2,269 cumulative lit pixels, three committed prefixes, GET 0x12b0, PUT 0x1554, REF unchanged. The optional host-side observer checks all color/depth words and refusal preservation, 24,077,364 checks. Stops before smooth LINE_LOOP, no frame or flip.
- Separate isolated smooth LINE_LOOP scope: 921,600 exact CPU/Vulkan RGBA pixels and independent depth oracle; 1,174 lit pixels and eight rejected mutations. Physical RSX coverage equivalence is not established.
- Opt-in production Lv2Process one-worker PPU thread pair with bounded TLS, real guest worker identity, blocking join, exit and stack lifetime. Owned fixture: 203 retired instructions (main 117, worker 86), guest exit 0. Default profiles remain unchanged, no event-flag queues or general scheduling support.
- Explicit opt-in legacy fixed32 SPUNAME note profile, strict default preserved; ROTQBY supported with 1,280 full-state checks. Pinned original public SPU ALU and FPU reach 127 and 40 instructions respectively before natural unsupported stops; they do not finish. External binaries are not shipped.
- Integrated Linux Release, targeted ASan/UBSan, five Vulkan/CPU reference targets and 301/301 Linux/native Windows QA passed. Native Windows original observer: 24,077,364 checks, exit 0. Linux CI passed; Windows UCRT64 exposed a test-harness path comparison mismatch, corrected in current source.

## New in 0.45

- A separate host-installed bounded prefix renderer now consumes two real draw commands from the unchanged public graphics homebrew: POINTS and stippled LINES, 100 then 184 cumulative lit pixels in the original guest A/Z buffer at 1280×720. GET advances from 0x1000 to 0x1238 then 0x1278, PUT remains 0x1554, REF remains all ones. The next unsupported BEGIN_END mode 4 stops after 18,575 guest instructions; there is no complete frame or flip. Each accepted prefix has an independent complete color/depth oracle, later rejected work preserves completed prefixes, and the previous whole-batch atomicity is retained. The physical RSX rasterization tie convention is not established.
- The next actual wide LINE_STRIP scope separately matches Vulkan for 921,600/921,600 color pixels and a complete independent CPU depth oracle: 2,085 lit pixels. This scope is not yet accepted by the live original prefix path.
- Standalone verified thread-pair scheduler with two genuine PPU TLS data/BSS instances and guard-protected 4 KiB worker stack. Both contexts execute 120 instructions total; raw exit/join and worker cleanup verified across slice sizes. Parent TLS/BSS remains isolated. The production LV2 thread-create path is still unsupported; the TCB system area is deliberately incomplete.
- Eight SPU generate-control instructions (CBD/CBX, CHD/CHX, CWD/CWX, CDD/CDX), 27,713 independent state cases. Read-only PT_LOAD observer from the unchanged public SPU ALU ELF advances from CWD at 51 instructions to ROTQBY after 72; control vector and all local-store bytes checked. The default CLI still rejects the original ELF's non-terminated SPUNAME note; no original CLI compatibility claim.
- Integrated Linux Release, targeted ASan/UBSan, four Vulkan/CPU reference targets and 281/281 Linux/native Windows QA passed. Native Windows original observer: 12,976,780 checks, exit 0. Both GitHub Actions passed at `cec8f7d`.

## New in 0.44

- An owned guest completes two POINTS draws and queues a validated display-buffer flip. An explicit headless latch copies all 256 ARGB pixels into a front buffer before the guest observes DONE. 1,100 guest instructions, six imports and exit 0; 28,979 transactional assertions. No physical display, VSYNC, IRQ, present, game frame or FPS is modeled.
- Separate private CPU evaluation of the next actual original stippled horizontal LINES scope matches Vulkan on all 921,600 color pixels; exact independent CPU depth oracle with 84 lit/depth writes. Measured narrow geometry only, not a consumed original FIFO or general physical-console rasterization result.
- Two exact VMX address-alignment instructions LVSL/LVSR with 65,536 targeted state/memory cases including reserved encodings. Original PSL1GHT insertion and scalar-splat routines checked 1,024/1,024 lanes each, with rejected corrupted oracles.
- Standalone owned verified PPU thread-pair scheduler experiment: actual second context, distinct NX stack, guest entry descriptor/TOC/argument, 97 total instructions, thread exit and blocking join; identical outcome across three slice sizes. Production LV2 thread creation, per-thread TLS/TCB and native original event-flag execution remain unsupported. No false thread success.
- Integrated Linux Release and targeted ASan/UBSan passed, including the thread-pair and headless flip tests. The original LINES/POINTS and owned POINTS independent Vulkan tests passed. 270/270 standalone Linux QA, Windows x64 cross-build and deterministic package verification passed. Native Windows QA passed 270/270. Both GitHub Actions passed at `fac5d6f`; no commercial title has booted.

## New in 0.43

- Two bounded sequential POINTS draws now share transaction-local color and depth. The owned guest retired 1,007 instructions, resolved two imports, committed two draws and exited with code 0; exact 54 colored pixels and 202 clear pixels, equal-depth overlap preserved. Failure in the second draw or padding validation rolls back both draws, clear, state and GET/REF. No flip.
- A separate private CPU evaluation of the first actual published POINTS scope (1280×720) matches the Vulkan color reference at 921,600/921,600 pixels. Exact CPU depth/stencil oracle, 100 lit pixels. The scoped host rasterization tie convention differs from the public expected PNG; therefore physical PS3 pixel equivalence is not established. The original guest transaction remains unconsumed.
- Six VMX floating-point extrema/comparison instruction families with Rc variants: 81,920 complete-state checks and exact pinned PSL1GHT raw function self-check, 3,072/3,072 lanes. A corrupted oracle is rejected; raw syscall sentinel is not a GameOS process exit.
- Bounded private event-flag cancel with no possible sleepers: 15 isolated cases and two CLI cases. The original public event test advances to 1,863/2,790 exact bytes, then stops at unimplemented PPU thread creation after 175,295 instructions. Actual waiters and thread creation are not simulated as successful.
- Integrated Linux Release, targeted ASan/UBSan, 260/260 Linux and native Windows QA passed. Windows x64 cross-build and archive verification passed. Both GitHub Actions passed at `883cdca`. No game frame or measured gameplay FPS.

## New in 0.42

- An opt-in POINTS transaction now accepts one bounded draw via a caller-provided renderer. An owned generated PS3 ELF retired 882 instructions, resolved two imports, completed one draw, and exited with code 0. Exactly 36 of 256 guest color pixels were drawn, 220 retained the clear color, and every depth/stencil and row-padding byte matched the independent expectation. The hardened test covers 17,767 assertions; a rejected transaction leaves guest memory and FIFO state unchanged.
- The independent owned-input CPU and Vulkan diagnostics match all 256 target pixels and the full 921,600-pixel host reference surface. This is not a game frame or a completed flip. The default CLI installs no point renderer; the original external graphics ELF still explicitly stops at the first draw with its guest framebuffer unchanged.
- Eleven VMX layout/shift operations: 45,056 full-state checks (including reserved and bounded model-limit cases). The pinned upstream PSL1GHT raw vector dot/transpose functions pass 1,024/1,024 and 4,096/4,096 result lanes respectively; corrupted-oracle controls reject. Raw syscall sentinels do not represent GameOS process exits.
- Isolated private event-flag timed waits advance a deterministic virtual deadline without inventing scheduler wakeups. 25 targeted state checks and three CLI checks passed. The pinned original event-flag ELF produced 1,214 of 2,790 expected TTY bytes exactly after 116,164 instructions and then stopped at cancellation syscall132.
- Integrated Linux Release, targeted ASan/UBSan and 255/255 Linux/native Windows QA passed. Windows x64 cross-build, archive verification and both GitHub Actions passed at `5095efa`.

## New in 0.41 (integrates 0.38–0.41)

- Bounded fragment binding, surface DMA and descriptor state, transactional masked ARGB8/Z24S8 clear, and primitive raster-state parsing. Owned guest clear-only batches perform exact color/depth/stencil memory updates; rejected batches leave guest memory and FIFO state unchanged.
- The original pinned graphics homebrew now reaches the first actual draw: BEGIN_END mode POINTS, DRAW_ARRAYS start 0/count 4, then END. All preceding state is staged, but the original batch still rejects the unsupported draw. A read-only observer verifies 7,372,800 original guest color/depth bytes remain unchanged on failure.
- Thirteen actual guest draw scopes replayed in original order on **one host Vulkan color/depth attachment**, 1280×720. Exactly one clear then twelve LOAD passes preserve color/depth. All 921,600 pixels matched an independently checked union of isolated scopes under documented reset assumptions. Retained-depth and smooth coverage witnesses pass. Scope 10 (smooth polygon fill) remains explicitly excluded; this is not a guest framebuffer write or completed flip.
- Four exact VMX fused/arithmetic instructions, 65,540 independent states. Pinned upstream PSL1GHT cross-product raw ELF checks 1,024/1,024 result lanes after 9,736 instructions and stops at its syscall with r3=0; a deliberately corrupted oracle is rejected. This is a raw self-check sentinel, not GameOS process termination.
- Opt-in immediate event flag wait/trywait: bounded satisfied AND/OR modes and clear semantics. Real waits requiring scheduling/timer remain explicit model-limit. 258 direct cases and CLI checks pass independently; external event flag reference still matches 260/2790 bytes and stops at the genuine unsatisfied timeout syscall85.

Integrated Linux Release, targeted ASan/UBSan, 244/244 standalone Linux and native Windows QA passed. Windows x64 cross-build and deterministic package verification passed. The native original guest reproduced the expected first-draw rejection after 18,574 instructions. Both GitHub Actions workflows passed at commit `49f4e2c`. No commercial games have booted; no gameplay FPS is claimed.

## New in 0.37

- Optional bounded vertex-array state: F32 components and packed U8x4, validated local backing range, format, stride, alignment, capacity and grouped method count. The original guest stages four vertex-array packets and reaches unsupported fragment-program address method `0x8e4` at IO `0x1160`. GET remains unchanged, and no drawing or flip has completed. 458 transactional checks cover 15 cases.
- Ten isolated genuine homebrew draw scopes: new BACK polygon fill and polygon point experiments use actual guest vertices, attributes, shaders and state. Both readbacks pass independent coverage/color checks (1,843,200 bounded valid pixels); the pinned public reference independently corroborates the fan pivot and point placement. These are not a completed framebuffer.
- Sixteen exact VMX formatting instructions (splat, integer pack, select and permute), 36,864 test states with 7,424 reserved encodings. An independently compiled raw PPC64 ELF using unchanged PSL1GHT vector-math half-float functions ran 22,792 guest instructions and checked 2,048/2,048 halfwords; it stopped at its syscall with r3=0, a self-check success marker rather than a GameOS process exit. Mutated oracle output was rejected.
- Opt-in bounded private LV2 event flags (create, destroy, get, set, clear): state-only, no wait, IRQ, cross-process IPC or scheduling. The original public event-flag test advanced from 2,713 instructions/unsupported syscall82 to 25,053 instructions/unsupported syscall85, with 260 exact TTY bytes and verified create error paths.
- Integrated Linux Release, targeted ASan/UBSan, 171/171 standalone Linux QA and all ten standalone Vulkan diagnostics passed. Windows x64 cross-build succeeded; native Windows QA also passed 171/171, and the original guest reproduced the expected rejection at method 0x8e4. A Windows MSYS2 test-path comparison issue was corrected without changing runtime behavior; Both GitHub Actions workflows passed following that correction.

## New in 0.36

- Optional transactional shader-parameter state: bounded vertex input/output masks, requested timeout metadata and 468 raw vec4 constant slots. The original guest stages three parameter packets and 19 words and reaches unsupported vertex array format method `0x1740` at IO `0x1140`. GET remains unchanged, and no drawing or flip has completed. 6,260 transactional checks cover 13 cases and rollback.
- Two additional actual-input stand-alone Vulkan scopes, QUAD_STRIP and QUADS, with the original guest attributes, shader inputs and matrices; the explicit index decomposition is corroborated by the pinned public reference image. Both 1280×720 readbacks pass independent coverage/color checks (1,843,200 bounded valid pixels and 52,952 strict-nearest interiors). Eight of 14 draw scopes have now been independently rendered in bounded diagnostics, not as one frame.
- Integrated Linux Release, targeted ASan/UBSan, and all eight standalone Vulkan diagnostics passed. Standalone Linux QA passed 147/147, and Windows x64 cross-build succeeded. Native Windows QA passed 147/147 and the original guest reproduced the expected rejection at method 0x1740. Linux and Windows UCRT64 GitHub Actions both passed at release commit `920287b`.

## New in 0.35

- Optional transactional transform state: bounded vertex-program load/start and complete raw instruction uploads into a 544-slot model. The original public graphics homebrew stages two transform packets, 22 words and five vertex microinstructions, then reached unsupported attribute input-mask method `0x1ff0`. The entire transaction remained rejected; GET did not advance and no shader was executed by the FIFO consumer.
- Two additional independently rendered authentic guest-input line scopes (LINES and LINE_STRIP), bringing the standalone Vulkan check to six of 14 draw scopes. Each isolated 1280×720 readback was independently validated and reproduced after recovery. These are not portions of a completed integrated framebuffer.
- Four VMX estimate instructions support only ISA-guaranteed results; normal hardware-dependent estimates remain explicit transactional model-limit. A separate CPU test suite covers 32,772 states. The original VPU produced 8,093,799 of 11,757,642 reference bytes exactly after 1,581,125,203 guest instructions, then encountered an uncovered VREFP estimate. No fabricated approximation, reference output substitution or successful guest exit.

Release 0.34 passed Linux and native Windows 117/117 QA and both GitHub workflows. 0.35 passed 132/132 Linux QA both before and after the environment reset; integrated Linux Release, targeted ASan/UBSan and all six isolated Vulkan diagnostics passed again. Native Windows QA also passed 132/132 cases, and the original guest reproduced the expected transform-state transaction rejection. Both Linux and Windows UCRT64 GitHub Actions passed on release commit `84a75af`. No commercial game has booted.

## New in 0.34

- Optional transactional GCM/RSX raster-state profile: bounded color masks, viewport, clip range and selected depth/clear registers. Genuine public graphics homebrew stages 9 packets/25 words before the next unimplemented transform-program-load method; the rejected transaction leaves GET unchanged. No draw or flip is consumed.
- Eight additional VMX floating-point rounding/conversion operations, including VRFIN, with 65,540 independently checked states. Hardware estimate instructions remain unsupported.
- Standalone Vulkan probes of three more actual public-homebrew draw scopes: TRIANGLES, TRIANGLE_STRIP and TRIANGLE_FAN. The probes use 24 original guest vertices, actual shaders and guest runtime constants, independently validating 2,764,800 bounded pixels and 74,780 strict-nearest interior pixels. Together with POINTS, four of 14 scopes are independently rendered under documented assumptions, not as one integrated guest framebuffer.

The integrated 0.34 Linux release and targeted ASan/UBSan tests passed. Standalone Linux QA passed 117/117 cases. Native Windows QA also passed 117/117 cases on an Intel Core i5-14600KF and NVIDIA GeForce RTX 4070, with the original homebrew reproducing the same rejected raster transaction. Linux and Windows UCRT64 GitHub Actions both passed at release commit `e462ea4`. The original VPU produced 8,091,783 matching bytes before encountering the hardware-estimate instruction VREFP; it did not terminate successfully.

## Verified milestones (0.32)

- Unmodified public PS3 graphics homebrew, `primitives.ppu.elf`, executed 18,574 guest instructions and 43 imports, registered display buffers and published 1,364 bytes of genuine RSX FIFO data (110 packets). PUT advanced to `0x1554`; the strict consumer rejected the first unsupported method and GET remained `0x1000`. No packets were consumed and no flip or frame completed.
- The independent, read-only RSX bridge decoded all 14 draw scopes and matched 86/86 source-vertex references, clip positions and colors against an independent oracle. The bridge deferred 97 effects and does not render a complete frame.
- A separate software-Vulkan probe rendered the first actual POINTS draw from four untransformed guest vertices, guest shaders and matrix constants into a 1280×720 host image. Each point covered 25 pixels; 64 interior and 921,456 exterior pixels were exact, with 80 point-edge pixels bounded to the expected point color or clear color. The probe has explicit depth-reset assumptions and does not write the guest framebuffer.
- New PPU square-root operations and nine VMX integer multiply-add/sum operations. An independent public VPU regression with the expanded opt-in TTY captured 8,091,027 of 11,757,642 reference bytes exactly after 1,580,640,698 guest instructions; the test stopped on the next unsupported instruction, not a successful guest exit.
- Experimental empty Sysutil callback queue, waiting flip state and bounded legacy flip command append. Earlier profiles retain their previous behavior.

The integrated Linux release suite, targeted ASan/UBSan regressions and standalone Linux QA (103/103) passed. Native Windows QA (103/103) also passed on an Intel Core i5-14600KF and NVIDIA GeForce RTX 4070. The unmodified public graphics homebrew reproduced the expected stop after 18,574 guest instructions and 43 imports, with PUT=0x1554 and GET=0x1000. These are native CPU/guest tests, not a native GPU frame or gameplay FPS result.

These are CPU conformance and standalone graphics diagnostics, not gaming benchmarks. See the [FIFO append notes](docs/GCM-FLIP-APPEND.md), [RSX bridge](docs/RSX-MATRIX-DRAW-BRIDGE-030.md), [POINTS probe](docs/RSX-FIRST-POINTS-032.md) and [historical notes](README.ru.md) for precise limitations.

## Roadmap

1. Extend PPU/SPU compatibility and guest process/thread lifecycle support.
2. Implement and validate GCM/RSX command execution, shaders, synchronization, framebuffers and display flips.
3. Produce a complete frame from genuine PS3 homebrew.
4. Work toward starting God of War III and entering gameplay.
5. Measure and optimize real gameplay for a stable 30 FPS (33.33 ms per frame), then investigate 60 FPS (16.67 ms).

The frame-rate targets are goals, not current results or release promises.

## Build and test

On Linux with a C++20 compiler, Make and Python 3:

```sh
make -j3 all test
```

For the Windows cross-build and QA workflow with Zig:

```sh
python3 -B tools/build_061.py --qa --run-qa -j 3
python3 -B tools/build_061.py --cxx zig --target windows-x64 --menu --qa -j 3
```

See [BUILD-061](docs/BUILD-061.md) for exact prerequisites and host-specific details. Native Windows builds include a launcher and QA executable. Running the packaged native QA executable does not require Python.

## Project scope

This repository contains emulator source, project-authored fixtures, build scripts and technical documentation. It does not distribute commercial games, firmware, decryption keys or externally sourced guest binaries. External homebrew and conformance programs are used as independent test references; their respective licenses apply.

Cellseed is an early prototype, not a security sandbox. Run only trusted, legally obtained guest test programs, never with elevated host privileges. The project uses bounded-memory checks and sanitizers, but has not undergone a comprehensive security audit.

A project-wide license has not yet been selected. Do not assume that public visibility grants a general reuse license.

### Historical release tooling

Only the active release build, package and QA entrypoints are maintained in this tree. Run `python3 -B tools/repository_hygiene.py <source-zip> --release 59` before publishing. Earlier standalone release wrappers and build pages remain available in [the archived 0.58 source revision](https://github.com/ahohon/Cellseed/tree/0dd6ccad00ac8f0fb294496f7ba1dba4a254ddbb). Cumulative QA case headers, fixture generators and conformance tests are retained.
