# Original PSL1GHT rsxtest: explicit front-face winding metadata only

Predecessor shade metadata full patch SHA256 cb47fdc9cf82d33e1cc715e613b6337eb2dc448a07c835f77d74813c9725b5eb; archive SHA256 5a378e14f72f0f6a3ef355211e186b2357cb149ce27ef3f2592b9e43607648b5. Apply patch with `patch -p1 --fuzz=0` after it, not to an arbitrary older branch.

Primary source: PSL1GHT MIT commit 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca, `ppu/include/rsx/nv40.h` lines4819–4821, `ppu/include/rsx/gcm_sys.h` lines175–177, `ppu/librsx/commands_impl.h` lines332–339. Explicit FRONT_FACE method 0x1834 and one payload 0x900 (clockwise) or 0x901 (counterclockwise). Original unchanged sample FIFO corroborates 0x901. No default is fabricated. Opt-in only; explicit winding register prohibits existing draw bridge invocation until real face classification/culling is proven. No new rendering, timing, physical calibration, host frame or gameplay.

Original plaintext open sample ELF size612776 SHA256 b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b, private provenance archive SHA256 e26c46c5a18f1311faa2a5fda335aa1946289d525307085567681b46404c7229. No commercial app/protected data.

Release:
```
make build/psl1ght_rsxtest_idle_barrier build/rsxtest_front_face_metadata
build/rsxtest_front_face_metadata /path/rsxtest.elf
build/psl1ght_rsxtest_idle_barrier /path/rsxtest.elf --front-face-metadata
```
Sanitizers: `make BUILD=build-sanitize CXXFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -std=c++20' LDFLAGS='-fsanitize=address,undefined -no-pie' build-sanitize/psl1ght_rsxtest_idle_barrier build-sanitize/rsxtest_front_face_metadata`; run same two binaries under `ASAN_OPTIONS=detect_leaks=0` (sandbox LSan disabled).

Direct cases: disabled gate, CW, CCW, invalid adjacent enum, invalid high bits, nonincrement packet, two-word packet, late unknown method, truncated packet. Separate test instances execute genuine initial guest idle PUT, then explicitly modified authored FIFO via same guest CPU STW (not authentic sample progression); compare unchanged labels+REF and GET on refusal, actual committed winding metadata only in two valid cases. 69,242 assertions/9 cases.

Authentic replay: second guest PUT PC1afb8 opcode913f0000, retired 5,212,039/153 imports, same FIFO815 words (3260 bytes) SHA256 af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693. New staged method0x1834/0x901 IO10cc. Natural next refusal IO10f8 method0208 value090a0145 (X8R8G8B8+Z24S8 linear descriptor). Whole second publication still rejected: PUT1cec GET1030; all815 FIFO words and1024 label words unchanged; explicit shade/front-face registers absent from committed metadata; 10 staged raster packets/26 writes and4 surface DMA packets, zero primitive/color/depth staged, one idle publication only. Sticky analytical VRSQRTE/VREFP and undefined MFOCRF taints retained. No actual framebuffer readback, draw or photo. Logs filtered to exact second-PUT/word/stop witnesses, not a graphics image.

The later same-version [XRGB descriptor metadata](RSXTEST-XRGB-DESCRIPTOR.md) and [owned immediate PPU FIFO receive](PSL1GHT-SPU-PPU-FIFO-RECEIVE.md) preserve earlier strict profiles; no second RSX commit or invented join.
