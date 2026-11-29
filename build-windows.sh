#!/usr/bin/env bash
# Maintainer-only cross-build; end users run the supplied EXEs without a compiler.
set -euo pipefail
cd -- "$(dirname -- "$0")"
CXX="${CXX:-x86_64-w64-mingw32-g++}"
flags=(-O3 -flto -std=c++17 -DNDEBUG -march=x86-64 -mtune=generic -static -static-libgcc -static-libstdc++ -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,--major-subsystem-version,6,--minor-subsystem-version,0 -s)
for name in prism_baseline prism_experimental alternatives frontier generate_large; do
    "$CXX" "${flags[@]}" "src/$name.cpp" -o "$name.exe"
done
"$CXX" "${flags[@]}" -municode src/measure_win.cpp -o measure_win.exe
