#!/usr/bin/env bash
# Builds SDL2 from its source release into .buildtools/sdl2-<version> (static library, headers, sdl2-config): the desktop
# app (port/desktop) links it statically, no Homebrew or system package needed. Safe to run again: does nothing when
# the version is already built. Needs only a C compiler and make (macOS: the Xcode command line tools).
# SDL2, not SDL3: SDL3 builds only with CMake.
# Bump on purpose: new version + the sha256 of its tar.gz (shasum -a 256).
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root

SDL_VERSION=2.32.10
SDL_SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
prefix=$PWD/.buildtools/sdl2-$SDL_VERSION

if [[ -x $prefix/bin/sdl2-config && -f $prefix/lib/libSDL2.a ]]; then
    echo "SDL $SDL_VERSION: $prefix"
    exit 0
fi

src=.buildtools/src
tar=$src/SDL2-$SDL_VERSION.tar.gz
mkdir -p "$src"
if [[ ! -f $tar ]]; then
    curl -sSfL -o "$tar.part" "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL2-$SDL_VERSION.tar.gz"
    mv "$tar.part" "$tar"
fi
echo "$SDL_SHA256  $tar" | shasum -a 256 -c --quiet - || { echo "error: $tar checksum mismatch" >&2; exit 1; }

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
tar -xzf "$tar" -C "$work"
jobs=$( (sysctl -n hw.ncpu || nproc) 2>/dev/null || echo 4)
echo "building SDL $SDL_VERSION (a few minutes; log: $src/sdl2-build.log) ..."
(
    cd "$work/SDL2-$SDL_VERSION"
    # macOS: PKG_CONFIG=false, no libraries found through a package manager's pkg-config (Homebrew), only the
    # system's. Linux: pkg-config finds the Wayland / PulseAudio / PipeWire headers (without it SDL builds without
    # them); SDL loads X11, Wayland and the sound libraries at run time (dlopen), so the program also starts where
    # one of them is missing.
    if [[ $(uname -s) == Darwin ]]; then
        PKG_CONFIG=false ./configure --prefix="$prefix" --disable-shared --enable-static
    else
        ./configure --prefix="$prefix" --disable-shared --enable-static
    fi
    make -j"$jobs"
    rm -rf "$prefix"
    make install
) >"$src/sdl2-build.log" 2>&1 || { echo "error: SDL build failed, see $src/sdl2-build.log" >&2; exit 1; }
echo "SDL $SDL_VERSION: $prefix"
