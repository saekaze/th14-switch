#!/usr/bin/env bash
# Checks the native fast paths against the original code on a th14.dat:
# tests/lzss_test.cpp (the LZSS decoder, every compressed entry) and
# tests/resample_test.cpp (the half-resolution texture filter, every such
# texture at several widths). Run scripts/fetch_upstream.sh first.
#
# Usage: scripts/run_tests.sh path/to/th14.dat
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DAT="${1:?usage: scripts/run_tests.sh path/to/th14.dat}"
GAME="$ROOT/upstream/ports/th14/runtimes/th12/th12_web/cpp/game"
OUT="${TMPDIR:-/tmp}/th14-tests"
mkdir -p "$OUT"
CXX="${CXX:-g++}"
FLAGS=(-std=c++17 -O2 -ffp-contract=off -fno-strict-aliasing -fno-exceptions -fno-rtti
       -include "$ROOT/native/NativeCompat.hpp" -DPORT_TITLE=14 -DTH_NATIVE_PLATFORM=1
       -DTH14_FAST_LZSS=1 -DTH14_LAZY_ARCHIVE=1 -DTH14_FAST_RESAMPLE=1
       -I"$ROOT/native" -I"$ROOT/native/shim" -I"$GAME" -I"$ROOT/upstream/common/include" -w)
COMMON=("$GAME/Archive.cpp" "$GAME/Lzss.cpp" "$GAME/ResourceCrypt.cpp" "$ROOT/native/Ptr32.cpp")
"$CXX" "${FLAGS[@]}" "$ROOT/tests/lzss_test.cpp" "${COMMON[@]}" -o "$OUT/lzss_test"
"$CXX" "${FLAGS[@]}" "$ROOT/tests/resample_test.cpp" "${COMMON[@]}" "$GAME/TextureImage.cpp" \
    "$GAME/ImageResample.cpp" "$ROOT/native/Parallel.cpp" -lpthread -o "$OUT/resample_test"
"$OUT/lzss_test" "$DAT"
"$OUT/resample_test" "$DAT" 960
