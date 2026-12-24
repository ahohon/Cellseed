# Original PSL1GHT rsxtest: bounded metadata-only XRGB/Z24S8 surface descriptor

Predecessor front-face full patch SHA256 19539e1e7e9c9667386f054bcc02714aa4e9f463eea86f568c2412c47fb60a2d; private proof archive SHA256 a146d706f677333e9c9ce6f04846a485323cf55d70229512c08dbc0ec38223db. Apply full patch after it with `patch -p1 --fuzz=0`.

Primary source: pinned MIT PSL1GHT commit 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca, `ppu/include/rsx/gcm_sys.h` color X8R8G8B8=5, depth Z24S8=2, linear=1, center1=0, target0=1; `ppu/include/rsx/nv40.h` RT_FORMAT bit fields; `ppu/librsx/commands_impl.h` lines112–167 `SetSurface` emits exact 32-word descriptor (DMA, format/pitch/offset, target, window and clipped dimensions). Width and height format nibbles are floor(log2), actual clip dimensions determine bounds. No hardware X storage interpretation.

New explicit gate is disjoint from old probe/preserve-X/renderer profiles. Single local target A, origin0, linear single-sample X8R8G8B8+Z24S8, bounded width/height/pitch, fully backed readable and writable active spans, no overlap. B/C/D inactive placeholders are aligned bounded metadata only (no read or write); no assumption of old rsxtimestamp aliases. Explicit `metadata_only_xrgb` refuses clear, drawing and flip before any pixel change; old A8R8G8B8 default/probe profile unchanged. No pixel claims or new frame. No physical PS3 rendering/coverage/timing/calibration claimed.

Original plaintext open sample ELF size612776 SHA256 b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b, private provenance archive SHA256 e26c46c5a18f1311faa2a5fda335aa1946289d525307085567681b46404c7229. No commercial app/protected data.

Release:
```
make build/psl1ght_rsxtest_idle_barrier build/rsxtest_xrgb_descriptor_metadata
build/rsxtest_xrgb_descriptor_metadata /path/rsxtest.elf
build/psl1ght_rsxtest_idle_barrier /path/rsxtest.elf --xrgb-descriptor-metadata
make test-xrgb-clear-probe
```
Sanitizers: `make BUILD=build-sanitize CXXFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -std=c++20' LDFLAGS='-fsanitize=address,undefined -no-pie' build-sanitize/psl1ght_rsxtest_idle_barrier build-sanitize/rsxtest_xrgb_descriptor_metadata`; run same two binaries under `ASAN_OPTIONS=detect_leaks=0` (sandbox LSan disabled).

Direct cases: disabled gate, valid 64x64, valid 48x33 padded pitch and distinct backed inactive placeholders, invalid MSAA, nonlocal DMA, active overlap, overrun, insufficient pitch, exponent mismatch, target B, truncation, late clear F3, late draw, late unknown, late flip, valid descriptor then forbidden depth clear. Explicit independently authored test FIFOs after genuine initial idle PUT; not authentic sample progression. Exact pre/post active backing, including X high bytes, row padding, before/after guards and inactive placeholders plus label/REF preserved. Direct 186,973 assertions/16 cases. Legacy XRGB clear probe 5,195 assertions/23 cases unchanged.

Authentic second PUT PC1afb8 opcode913f0000, retired 5,212,039/153 imports, same FIFO815 words (3260 bytes) SHA256 af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693. Real original surface format0x090a0145, 1280x720, pitch5120 each, active color local0xf57afc0 and depth0xee72f40, B/C/D offset0 pitch64, clip origin0/targetA. Whole descriptor validated only in staged copy, then next real refusal method0x1fd8 value1 at IO11f8. Staged20 raster packets/52 writes and11 surface packets/21 writes with completed descriptor, zero primitive/color/depth staged. All815 FIFO words,1024 label words, both active backing spans including 16-byte before/after guards (7,372,864 bytes) unchanged byte-for-byte; PUT1cec GET1030. Committed surface remains absent, one idle publication only; no new renderer or frame. Sticky analytical VRSQRTE/VREFP and undefined MFOCRF taints retained. Native logs filtered to exact second-PUT/word/stop witnesses, not a graphics image.
