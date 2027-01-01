#!/usr/bin/env bash
# Builds the desktop app for this machine (port/desktop/main.c: SDL2 + the C core, the data built in) and puts it into
# build/macos or build/linux.
#   port/scripts/desktop.sh           build only
#   port/scripts/desktop.sh --run     build and start (a running desktop app of this checkout is closed first);
#                                     more arguments go to the app (--run --start game)
# SDL2 is built from source into .buildtools/ on first use (scripts/sdl.sh): no Homebrew or system package.
# Called by `make desktop-build`, `make desktop-run` and `make build`.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
case "$(uname -s)" in
    Darwin) os=macos ;;
    Linux) os=linux ;;
    *) echo "unknown system $(uname -s) (Windows: not yet)" >&2; exit 1 ;;
esac
scripts/sdl.sh >/dev/null
sdl=$(cd ../.buildtools && pwd)/sdl2-2.32.10/bin/sdl2-config
# shellcheck source-path=SCRIPTDIR source=cbuild.sh
source scripts/cbuild.sh
cbuild_core
cbuild_version
out=../build/$os
mkdir -p "$out"
# shellcheck disable=SC2046 # sdl2-config prints a list of flags, split on purpose
cbuild_obj desktop/main.c "$COBJ/desktop_main.o" $("$sdl" --cflags)
extra=()
if [[ $os == macos ]]; then # the About window (Objective-C, ARC)
    obj=$COBJ/macos_about.o
    if [[ ! -f $obj || desktop/macos_about.m -nt $obj || desktop/macos_about.h -nt $obj ]]; then
        # shellcheck disable=SC2086 # ARCH_FLAGS: a list of flags (or none), split on purpose
        cc $ARCH_FLAGS -O2 -fobjc-arc -Wall -Wextra -Werror -Wno-unused-parameter -c desktop/macos_about.m -o "$obj"
    fi
    extra=("$obj")
fi
# new file + rename: macOS kills a signed program whose file was overwritten in place
# shellcheck disable=SC2086,SC2046 # ARCH_FLAGS and sdl2-config: lists of flags, split on purpose
cc $ARCH_FLAGS -o "$out/crack.new" "$COBJ/desktop_main.o" ${extra[@]+"${extra[@]}"} "$COBJ/version.o" "${CORE_OBJS[@]}" \
    $("$sdl" --static-libs)
mv -f "$out/crack.new" "$out/crack"
if [[ $os == linux ]]; then # the icon for the AppImage and the Flatpak (from art/icon.png, made with the assets)
    cp ../build/work/icons/icon_256.png "$out/crack.png"
fi
echo "build/$os/crack $(cat "$COBJ/version.c" | sed 's/.*"\(.*\)".*/\1/')"
if [[ "${1:-}" == --run ]]; then
    shift
    # one instance: a desktop app of this checkout that still runs is closed first (SIGTERM = SDL_QUIT, as closing
    # its window), forced after 3 s
    root=$(cd .. && pwd)
    for pid in $(pgrep -f 'build/(macos|linux)/crack( |$)' || true); do
        cwd=$(lsof -a -p "$pid" -d cwd -Fn 2>/dev/null | sed -n 's/^n//p' || readlink "/proc/$pid/cwd" 2>/dev/null || true)
        [[ $cwd == "$root" || $cwd == "$root"/* ]] || continue
        echo "closing the running desktop app (process $pid)"
        kill "$pid" 2>/dev/null || continue
        for _ in $(seq 30); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
        kill -9 "$pid" 2>/dev/null || true
    done
    exec "$out/crack" "$@"
fi
