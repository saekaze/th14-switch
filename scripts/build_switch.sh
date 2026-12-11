#!/usr/bin/env bash
# Build touhou14.nro (devkitPro devkitA64 + libnx + switch-portlibs, or the
# devkitpro/devkita64 docker image). Run scripts/fetch_upstream.sh first.
#
#   scripts/build_switch.sh          # SDL3 stack (once) + game
#   scripts/build_switch.sh game     # game only
#
# The SDL3 stack is built into ext/prefix: SDL3 with the libnx video, audio and
# input backend (platform/switch/sdl3-switch.patch, from neomody77/sdl3-switch,
# plus our GLES3 context, thread priority and AUDOUT buffering fixes) and
# SDL3_ttf on the portlibs FreeType.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
EXT="$ROOT/ext"
PREFIX="$EXT/prefix"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 2)}"
SDL_TAG="${SDL_TAG:-release-3.4.2}"
SDL_TTF_TAG="${SDL_TTF_TAG:-release-3.2.2}"
: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO
TOOLCHAIN="$DEVKITPRO/cmake/Switch.cmake"
[ -f "$TOOLCHAIN" ] || { echo "devkitPro not found at $DEVKITPRO"; exit 1; }

build_deps() {
    mkdir -p "$EXT"
    if [ ! -f "$PREFIX/lib/libSDL3.a" ]; then
        [ -d "$EXT/SDL" ] || {
            git clone -q --depth 1 -b "$SDL_TAG" https://github.com/libsdl-org/SDL.git "$EXT/SDL"
            (cd "$EXT/SDL" && git apply -p3 "$ROOT/platform/switch/sdl3-switch.patch" \
                           && git apply "$ROOT/platform/switch/sdl3-switch-gles3.patch" \
                           && git apply "$ROOT/platform/switch/sdl3-switch-threads.patch" \
                           && git apply "$ROOT/platform/switch/sdl3-switch-audio.patch")
        }
        cmake -S "$EXT/SDL" -B "$EXT/SDL/build-switch" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
            -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
            -DSDL_TEST_LIBRARY=OFF -DCMAKE_INSTALL_PREFIX="$PREFIX"
        cmake --build "$EXT/SDL/build-switch" -j"$JOBS"
        cmake --install "$EXT/SDL/build-switch"
    fi
    if [ ! -f "$PREFIX/lib/libSDL3_ttf.a" ]; then
        [ -d "$EXT/SDL_ttf" ] || git clone -q --depth 1 -b "$SDL_TTF_TAG" https://github.com/libsdl-org/SDL_ttf.git "$EXT/SDL_ttf"
        cmake -S "$EXT/SDL_ttf" -B "$EXT/SDL_ttf/build-switch" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
            -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_INSTALL_PREFIX="$PREFIX" \
            -DBUILD_SHARED_LIBS=OFF -DSDLTTF_SAMPLES=OFF -DSDLTTF_TESTS=OFF -DSDLTTF_VENDORED=OFF \
            -DSDLTTF_HARFBUZZ=OFF -DSDLTTF_PLUTOSVG=OFF
        cmake --build "$EXT/SDL_ttf/build-switch" -j"$JOBS"
        cmake --install "$EXT/SDL_ttf/build-switch"
    fi
}

[ "${1:-all}" = game ] || build_deps
cmake -S "$ROOT" -B "$ROOT/build-switch" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DCMAKE_BUILD_TYPE=Release -DTH14_SDL3_PREFIX="$PREFIX"
cmake --build "$ROOT/build-switch" -j"$JOBS"
ls -lh "$ROOT/build-switch/touhou14.nro"
