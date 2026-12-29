#!/usr/bin/env bash
# Gusherz: the extra checks that need Linux (or WSL), on top of python tools/build_all.py.
#
#   tools/check_linux.sh        engine and panel tests under ASan/UBSan, arm32 libc-import check
#
# Run tools/build_all.py first (it makes the arm32 build this inspects). Needs g++, readelf and python3; zig from the
# SDK, from $ZIG, or ~/mftools/zigpkg/ziglang/zig. The SDK is two folders up (<sdk>/plugins/Gusherz) or $MPC_SDK.
set -euo pipefail
PROJ="$(cd "$(dirname "$0")/.." && pwd)"
SDK="${MPC_SDK:-$(cd "$PROJ/../.." && pwd)}"
SLUG=gusherz
cd "$PROJ"
ZIG="${ZIG:-$(command -v zig || echo "$HOME/mftools/zigpkg/ziglang/zig")}"
[ -n "${PYLIB:-}" ] && export PYTHONPATH="$PYLIB${PYTHONPATH:+:$PYTHONPATH}"
[ -d "$HOME/mftools/pylib" ] && export PYTHONPATH="$HOME/mftools/pylib${PYTHONPATH:+:$PYTHONPATH}"
ZIGARG=(); [ -x "$ZIG" ] && ZIGARG=(--zig "$ZIG")
[ -f "$SDK/tools/build.py" ] || { echo "No MPC Plugin SDK at $SDK (set MPC_SDK)"; exit 1; }

echo "== DSP tests (ASan/UBSan)"
mkdir -p build/linux
for t in engine_test panel_test; do
  ( g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -DGC_MEMORY_CHECK -Isrc -isystem "$SDK/framework" "tests/$t.cpp" -o "build/linux/$t"
    "./build/linux/$t" > "build/linux/$t.log" 2>&1 || { cat "build/linux/$t.log"; exit 1; } ) &
done
wait -n; wait -n
echo "ok"

echo "== arm32 imports that pass structs to libc (the DualBank fstat lesson)"
ARM32=$(find build -name "$SLUG-arm32.so" | head -1)
[ -n "$ARM32" ] || { echo "no arm32 build: run python tools/build_all.py first"; exit 1; }
if readelf --dyn-syms "$ARM32" | grep -E ' (fstat|stat|lstat|__fxstat|__xstat)' ; then
  echo "WARNING: struct-passing libc call in arm32 build"; else echo "none"; fi

echo "== all Linux checks passed"
