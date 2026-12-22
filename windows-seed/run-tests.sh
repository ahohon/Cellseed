#!/usr/bin/env bash
# Build the existing Makefile targets; use no guest software or firmware.
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
cd -- "$root"

case "${1-}" in
  '') mode=ucrt ;;
  --host-check) mode=host ;;
  *) printf 'usage: bash windows-seed/run-tests.sh [--host-check]\n' >&2; exit 2 ;;
esac
(( $# <= 1 )) || { printf 'Too many arguments\n' >&2; exit 2; }

for makefile in Makefile rsxseed/Makefile bridge-seed/Makefile raster-seed/Makefile rsx-draw-seed/Makefile; do
  [[ -f "$makefile" ]] || { printf 'Expected archive layout; missing %s\n' "$makefile" >&2; exit 2; }
done
[[ -f include/cellseed/cpu.hpp ]] || { printf 'Cellseed sources must be in the archive root\n' >&2; exit 2; }

if [[ "$mode" == host ]]; then
  printf 'HOST CHECK ONLY (not a Windows build or run)\n'
  build=build-windows-host-check
  python=python3
else
  [[ "${MSYSTEM-}" == UCRT64 ]] && [[ "$(command -v g++)" == /ucrt64/bin/g++* ]] ||
    { printf 'Run from MSYS2 UCRT64 after installing the listed packages.\n' >&2; exit 2; }
  [[ "$(g++ -dumpmachine)" == x86_64-w64-mingw32 ]] ||
    { printf 'The selected compiler is not the native Windows x64 compiler.\n' >&2; exit 2; }
  /ucrt64/bin/python.exe -c 'import sys; sys.exit(0 if sys.platform == "win32" else 1)'
  pacman -Q make diffutils mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-python
  g++ --version
  /ucrt64/bin/python.exe --version

  # Compatibility glue scoped to these tests; no edits to checked-out sources.
  shim=$(mktemp -d)
  trap 'rm -rf -- "$shim"' EXIT
  cat > "$shim/cellseed-python-ucrt" <<'PYSH'
#!/usr/bin/bash
set -euo pipefail
# Current CLI test runners pass a binary path as the second positional
# argument. Give native Python the actual filename if the linker added .exe:
# CreateProcessW does not add it for a path-qualified module token.
if (( $# >= 2 )); then
  case "${1##*/}" in
    cli_test.py|*_cli.py|test_prx_runtime.py|test_prx_libc.py|test_tty_cli.py)
      if [[ -f "$2.exe" ]]; then set -- "$1" "$2.exe" "${@:3}"; fi
      ;;
  esac
fi
exec /ucrt64/bin/python.exe "$@"
PYSH
  cat > "$shim/grep" <<'GREPSH'
#!/usr/bin/bash
set -euo pipefail
# Scope CRLF normalization to exact-line assertions on generated logs.
if (( $# == 3 )) && [[ "$1" == -Fx && "$3" == build-ucrt/*.txt ]]; then
  /usr/bin/sed 's/\r$//' -- "$3" | /usr/bin/grep -Fx -- "$2"
else
  exec /usr/bin/grep "$@"
fi
GREPSH
  chmod +x "$shim/cellseed-python-ucrt" "$shim/grep"
  export PATH="$shim:$PATH"
  build=build-ucrt
  python=cellseed-python-ucrt
fi

make -j2 test "BUILD=$build" CXX=g++ "PYTHON=$python"
make -C rsxseed -j2 test "BUILD=$build" CXX=g++ "PYTHON=$python"
make -C bridge-seed -j2 test "BUILD=$build" CXX=g++ "PYTHON=$python" CELLSEED=..
make -C raster-seed -j2 test "BUILD=$build" CXX=g++ "PYTHON=$python"
make -C rsx-draw-seed -j2 test test-guest "BUILD=$build" CXX=g++ "PYTHON=$python" CELLSEED=..
