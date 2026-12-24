# Original PSL1GHT rsxtest: explicit shade-model register metadata only

Predecessor: exact frozen second-publication witness from `rsxtest-lbzx-reuse/Cellseed` (observer proof SHA256 30eddb3a4036cc7662b801bcfd0227fdaaa14fff38db607cef6b8a44f3562745). Apply production/full patch with `patch -p1 --fuzz=0` after it, not to an arbitrary older branch.

Primary source: PSL1GHT MIT commit 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca, `ppu/include/rsx/nv40.h` lines4606–4608, `ppu/include/rsx/gcm_sys.h` lines519–521, `ppu/librsx/commands_impl.h` lines190–197. Explicit SHADE_MODEL method 0x368 and single payload 0x1d00 (flat) or 0x1d01 (smooth). Original sample's unchanged real FIFO is the corroborating witness. No shader interpolation, raster coverage, timing, physical calibration, host frame or gameplay is modeled. Opt-in only; explicit shade register causes the existing draw bridge to refuse rather than silently ignore unknown interpolation semantics. No initial default is invented.

Original plaintext open sample ELF size612776 SHA256 b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b, private build-provenance archive SHA256 e26c46c5a18f1311faa2a5fda335aa1946289d525307085567681b46404c7229. No commercial app/protected data.

Reproduce Release:
```
make build/psl1ght_rsxtest_idle_barrier build/rsxtest_shade_metadata
build/rsxtest_shade_metadata /path/rsxtest.elf
build/psl1ght_rsxtest_idle_barrier /path/rsxtest.elf --shade-metadata
make test-raster-state
```
Reproduce sanitizer: `make BUILD=build-sanitize CXXFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -std=c++20' LDFLAGS='-fsanitize=address,undefined -no-pie' build-sanitize/psl1ght_rsxtest_idle_barrier build-sanitize/rsxtest_shade_metadata`; run same two binaries under `ASAN_OPTIONS=detect_leaks=0` (sandbox LSan disabled).

Direct cases: disabled gate, flat, smooth, invalid adjacent enum, invalid high bits, nonincrement packet, two-word packet, late unknown method, truncated packet. Separate test instances execute genuine initial guest idle PUT, then explicitly modified authored test FIFO through same guest CPU STW (not represented as authentic progression); compare unchanged labels+REF and GET on refusal, actual committed metadata only in two valid cases. Existing raster-state profile 230 assertions/11 cases passes unchanged.

Authentic replay: original guest second PUT PC1afb8 opcode913f0000, retired 5,212,039/153 imports, same 815 words (3260 bytes) SHA256 af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693. First new admitted transaction staging is shade model 0x368/0x1d01 at IO10bc. Next natural refusal at IO10cc, method0x1834 value0x901. Whole second batch still rejected; PUT1cec GET1030; all815 FIFO words and1024 label words unchanged; explicit shade register remains absent in committed state; 9 staged raster packets/25 writes; zero surface/primitive/color/depth staged. One idle publication only, no draw/frame. Sticky analytical VRSQRTE/VREFP and undefined MFOCRF taints retained. Native logs filtered to exact second-PUT/word/stop witnesses, not a graphics image.

The later same-version [CLGTBI/XSBH](SPU-CLGTBI-XSBH.md), [BRHNZ](SPU-BRHNZ.md), [USER mailbox](PSL1GHT-SPU-USER-EVENT-MAILBOX.md), [SPU exit](PSL1GHT-SPU-THREAD-EXIT.md), and [front-face metadata](RSXTEST-FRONT-FACE-METADATA.md) preserve earlier strict profiles and no second RSX commit or PPU event receive claim.
