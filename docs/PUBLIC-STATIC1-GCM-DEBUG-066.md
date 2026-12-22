# Stateful opt-in GCM debug level and next actual static1 stop (0.66)

Continuation of the [actual static1 process trace and large arena](PUBLIC-STATIC1-LARGE-ARENA-065.md).
Unmodified pinned public ELF SHA-256
`1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c`.
This optional capture-only diagnostic enables one additional actual
GCM import after real guest initialization. It does not render.

## ABI and state

Pinned primary [RPCS3 open implementation, debug-level setter](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L575-L589)
provides the void(s32) function name and state semantics.
[Primary enum definitions](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/RSX/gcm_enums.h#L28-L33)
distinguish named LEVEL0, LEVEL1, LEVEL2 from their **wire values 1, 2, 3**.
Raw 0 is not named LEVEL0. The independent computation following
[pinned public ppu_generate_id](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/PPUModule.cpp#L58-L75)
gives NID 0x51c9d62b from the function name and published hash suffix.
The same source names the initial renderer debug level LEVEL0
([RSXThread.h](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/RSX/RSXThread.h#L238)).

An explicit opt-in state defaults to wire1, request count0. The
library-qualified import is accepted only with the admitted actual main
CPU/memory and initialized GCM/RSX context. Successful exact raw arguments
1/2/3 store the requested wire value and increment the request count.
No return value is fabricated: the entire GPR array, including r3,
remains unchanged for this void import. No guest memory, PUT/GET/REF,
FIFO cursor, process quota or renderer output changes. No host logging
policy is inferred or changed. Out-of-domain raw values (including zero,
out-of-range signed/unsigned and noncanonical high bits), before-context
and request-counter overflow are explicit model stops, not silent success.
Ordinary previous profiles still refuse the import; the existing actual
static1 large-arena mode without this new option continues to stop there.

Owned negative/positive guest fixtures exercise real bound import stubs,
actual GCM init, wire1/2/3 and repeated valid writes; actual raw0, raw4,
negative and wide argument 0x100000002 after one committed valid record;
preinit invalid and old profile gate. All 77 checks passed, including
unchanged GPR array and snapshots of context, PUT/GET/REF, unpublished FIFO
sentinels, quota and accepted-publication count. Malformed tests never
modify the external ELF.

## Actual unchanged static1 outcome

The prior actual 18MiB user allocation and GCM init succeed as in 0.65.
At guest retired=3943 the actual `cellGcmSys:0x51c9d62b` call receives
r3=2 (named LEVEL1). At retired=3944 it returns through the existing guest
stub with r3=2 unchanged; the bounded state records wire2/requests1.
Actual video-state and resolution imports then proceed. Next natural stop:

- `cellGcmSys:0x055bd74d` at pc0x1ff0008, retired4069, 27 import calls,
  no TTY. Actual raw r3=0x1400 (5120). Independent NID computation names
  `cellGcmGetTiledPitchSize`; pinned [primary implementation](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L419-L429)
  uses a discrete pitch table. This patch does not add that import.
- Context still actual 0x60000000, begin=current0x30101000, end0x30107ffc,
  PUT=GET0x1000, accepted publications0, FIFO bytes0. No shader upload,
  render or frame claim.

Two deterministic original guest runs with the new option are verified,
input ELF SHA before/after. Prior default and large-arena-without-debug
traces remain explicit natural failures at their original barriers.

```sh
make test-gcm-debug-output
make test-public-static1-debug-output STATIC1_ELF=/path/to/rsx_fp_static_test1.ppu.elf
```

All external inputs are fetched independently and never bundled.
