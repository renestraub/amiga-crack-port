#!/usr/bin/env bash
# Builds the desktop app for this machine (port/desktop/main.c: SDL2 + the C core, the data built in) and puts it into
# build/macos or build/linux.
#   port/scripts/desktop.sh           build only
#   port/scripts/desktop.sh --run     build and start; more arguments go to the app (--run --start game)
# SDL2 is built from source into .buildtools/ on first use (scripts/sdl.sh): no Homebrew or system package.
# Called by `make desktop` and `make build`.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
case "$(uname -s)" in
    Darwin) os=macos ;;
    Linux) os=linux ;;
    *) echo "unknown system $(uname -s) (Windows: not yet)" >&2; exit 1 ;;
esac
scripts/sdl.sh >/dev/null
sdl=$(cd ../.buildtools && pwd)/sdl2-2.32.10/bin/sdl2-config
source scripts/cbuild.sh
cbuild_core
cbuild_version
out=../build/$os
mkdir -p "$out"
cbuild_obj desktop/main.c "$COBJ/desktop_main.o" $("$sdl" --cflags)
# new file + rename: macOS kills a signed program whose file was overwritten in place
cc -o "$out/crack.new" "$COBJ/desktop_main.o" "$COBJ/version.o" "${CORE_OBJS[@]}" $("$sdl" --static-libs)
mv -f "$out/crack.new" "$out/crack"
echo "build/$os/crack $(cat "$COBJ/version.c" | sed 's/.*"\(.*\)".*/\1/')"
if [[ "${1:-}" == --run ]]; then
    shift
    exec "$out/crack" "$@"
fi
