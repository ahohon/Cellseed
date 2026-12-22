# Changelog

## 0.29

- Added bounded virtual video configuration, display-buffer registration and callback registry profiles.
- Extended scalar PPU floating-point operations and SPU integer/float conversions.
- Native Windows and Linux QA passed all 77 cases.
- Unmodified public graphics homebrew progressed through initialization to `cellSysutilCheckCallback`; no full frame or flip was observed.
- Separate Vulkan reference diagnostics verified selected shader operations. Commercial game compatibility remains unverified.

## 0.26

- Initial bounded GCM segment profile and real guest memory mapping.
- Original public graphics homebrew progressed beyond `_cellGcmInitBody`.
- Validated selected DP4 vertex shader operations and expanded native QA.

## 0.25 and earlier

- Incremental PPU/SPU interpreters, guest ELF loading, selected system services, diagnostic graphics and a native Windows launcher.
- Original public Hello World emitted its expected output, but guest termination remained unsupported.

See [historical technical notes](README.ru.md) for detailed earlier milestones.
