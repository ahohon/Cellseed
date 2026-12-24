# Original PSL1GHT rsxtest: explicit texture cache invalidation event metadata

Predecessor XRGB descriptor full patch SHA256 60adde753fa309ccc4b944627aef2ca1e4c302849d23963180925097a858beef and private checkpoint archive SHA256 b15f33a4e7f724ad09d174b119c319992319cd8a20cec7baf421ed90d6de41a7. Apply patch after it with `patch -p1 --fuzz=0`.

Primary source: pinned MIT PSL1GHT commit 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca, `ppu/include/rsx/gcm_sys.h` lines231–233 defines fragment invalidation1 and vertex invalidation2; `ppu/include/rsx/commands_inc.h` lines301–307 enumerates those two values; `ppu/include/rsx/nv40.h` line5078 method0x1fd8; `ppu/librsx/commands_impl.h` lines985–991 emits one payload. No cache contents or physical cache timing modeled. New explicit opt-in event generations record separate fragment and vertex invalidation epochs only, with overflow guard, transaction commit/rollback. Draw bridge excluded and draw refusal retained; old profiles unchanged. No texture read, sampling, pixels, frame or gameplay.

Original plaintext open sample ELF size612776 SHA256 b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b, private provenance archive SHA256 e26c46c5a18f1311faa2a5fda335aa1946289d525307085567681b46404c7229. No commercial app/protected data.

Release:
```
make build/psl1ght_rsxtest_idle_barrier build/rsxtest_texture_cache_metadata
build/rsxtest_texture_cache_metadata /path/rsxtest.elf
build/psl1ght_rsxtest_idle_barrier /path/rsxtest.elf --texture-cache-metadata
```
Sanitizers: `make BUILD=build-sanitize CXXFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -std=c++20' LDFLAGS='-fsanitize=address,undefined -no-pie' build-sanitize/psl1ght_rsxtest_idle_barrier build-sanitize/rsxtest_texture_cache_metadata`; run same two binaries under `ASAN_OPTIONS=detect_leaks=0` (sandbox LSan disabled).

Direct cases: disabled gate, fragment, vertex, invalid0/3/high bits, nonincrement packet, two-word packet, truncated packet, late unknown, valid fragment/vertex/fragment, subsequent late error after prior committed epochs, late invalid enum, late draw, later valid cumulative epochs. Separate authored FIFO test instances following genuine initial original guest idle commit; not authentic sample progression. Exact counters: repeated accepted events increment only matching stage; failed late event leaves prior committed generation unchanged, while rejection reports staged attempted increments. Texture storage and adjacent guards/labels/REF unchanged. 115,596 checks/15 cases.

Authentic second guest PUT PC1afb8 opcode913f0000, retired 5,212,039/153 imports, same FIFO815 words (3260 bytes) SHA256 af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693. Real invalidation0x1fd8/1 staged fragment generation1, vertex0; committed generations both0 after next actual refusal IO1200 method0x1a00 value0xee62c00. Same staged complete XRGB surface metadata and all active backing plus guards unchanged7,372,864 bytes. Staged21 raster packets/53 writes and11 surface packets/21 writes, zero primitive/color/depth staged. All815 FIFO words and1024 label words unchanged, PUT1cec GET1030. One original idle publication only; no texture binding or draw committed. Sticky analytical VRSQRTE/VREFP and undefined MFOCRF taints retained. Native logs filtered to exact second-PUT/word/stop witnesses, not a graphics image.
