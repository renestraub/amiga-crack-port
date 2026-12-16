#!/usr/bin/env bash
# The frame-time bench of the Amiga version (make amiga-bench): the vAmiga emulator core, built from a pinned source
# commit, and the bench program port/tools/amiga/bench/vbench.cpp linked against it. Everything in .buildtools/:
#   .buildtools/cmake-<version>/        CMake (pinned binary release; vAmiga builds only with CMake, not part of Xcode)
#   .buildtools/vamiga-<commit>/src     the vAmiga source (https://github.com/dirkwhoffmann/vAmiga, GPL v3: a test tool,
#                                       never part of the game)
#   .buildtools/vamiga-<commit>/build   the CMake build: the core library (once, a few minutes) and vbench
# Prints the path of vbench. Safe to run again: only rebuilds what changed (vbench after an edit of its source).
# Bump on purpose: new commit / version + the sha256 of the archive (shasum -a 256).
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root

VAMIGA_COMMIT=6691bdd8687f3762bad7cab25feca662964dfb01   # main of 2026-12-02 (after v6.0b2), tested 2026-12-09
VAMIGA_SHA256=5c7f0ba203bf95a4579d63389f03ec0b1afa7dac0d7dec178392b5b39403f925
CMAKE_VERSION=3.31.6
CMAKE_SHA256=330b9514f5112e5ed4fb08b8b05803b776fd9b539a6ae12927d14dcc0ee2ba8d   # macos-universal

src=.buildtools/src
mkdir -p "$src"
fetch() {   # fetch <url> <file> <sha256>
    [[ -f $2 ]] || { curl -sSfL -o "$2.part" "$1" && mv "$2.part" "$2"; }
    echo "$3  $2" | shasum -a 256 -c --quiet - || { echo "error: $2 checksum mismatch" >&2; exit 1; }
}

# --- CMake: the pinned release on macOS, else one on the PATH (Linux: the system's)
if [[ $(uname) == Darwin ]]; then
    cm=.buildtools/cmake-$CMAKE_VERSION
    if [[ ! -x $cm/CMake.app/Contents/bin/cmake ]]; then
        tar=$src/cmake-$CMAKE_VERSION-macos-universal.tar.gz
        fetch "https://github.com/Kitware/CMake/releases/download/v$CMAKE_VERSION/cmake-$CMAKE_VERSION-macos-universal.tar.gz" "$tar" "$CMAKE_SHA256"
        rm -rf "$cm" && mkdir -p "$cm"
        tar -xzf "$tar" -C "$cm" --strip-components 1
    fi
    CMAKE=$PWD/$cm/CMake.app/Contents/bin/cmake
else
    CMAKE=$(command -v cmake) || { echo "error: cmake not found (install it with the system's package manager)" >&2; exit 1; }
fi

# --- the vAmiga source
v=.buildtools/vamiga-${VAMIGA_COMMIT:0:7}
if [[ ! -f $v/src/Core/VAmiga.h ]]; then
    tar=$src/vAmiga-$VAMIGA_COMMIT.tar.gz
    fetch "https://github.com/dirkwhoffmann/vAmiga/archive/$VAMIGA_COMMIT.tar.gz" "$tar" "$VAMIGA_SHA256"
    rm -rf "$v/src" && mkdir -p "$v/src"
    tar -xzf "$tar" -C "$v/src" --strip-components 1 "vAmiga-$VAMIGA_COMMIT/Core"
fi

# --- the core and vbench (port/tools/amiga/bench/CMakeLists.txt adds the core as a subproject)
jobs=$( (sysctl -n hw.ncpu || nproc) 2>/dev/null || echo 4)
log=$v/build.log
# an Xcode update can remove the SDK the cached configuration points to: configure again then
sysroot=$(sed -n 's/^CMAKE_OSX_SYSROOT:PATH=//p' "$v/build/CMakeCache.txt" 2>/dev/null || true)
[[ -z $sysroot || -d $sysroot ]] || rm -f "$v/build/CMakeCache.txt"
if [[ ! -f $v/build/CMakeCache.txt ]]; then
    echo "building the vAmiga core (once, a few minutes; log: $log) ..." >&2
    "$CMAKE" -S port/tools/amiga/bench -B "$v/build" -DCMAKE_BUILD_TYPE=Release -DVAMIGA_SRC="$PWD/$v/src" >"$log" 2>&1 \
        || { echo "error: CMake configure failed, see $log" >&2; exit 1; }
fi
"$CMAKE" --build "$v/build" --target vbench vload vplay -j"$jobs" >>"$log" 2>&1 || { echo "error: build failed, see $log" >&2; exit 1; }
echo "$v/build/vbench"   # the last line; vload (amiga_loadtest.sh) lies next to it
