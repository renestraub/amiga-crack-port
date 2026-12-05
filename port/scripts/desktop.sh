#!/usr/bin/env bash
# Builds the desktop app for this machine (port/desktop/main.c: SDL2 + the C core, the data built in) and puts it into
# build/macos or build/linux.
#   port/scripts/desktop.sh           build only
#   port/scripts/desktop.sh --run     build and start; more arguments go to the app (--run --start game)
# SDL2 is built from source into .tools/ on first use (scripts/sdl.sh): no Homebrew or system package.
# Called by `make desktop` and `make build`.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
case "$(uname -s)" in
    Darwin) os=macos ;;
    Linux) os=linux ;;
    *) echo "unknown system $(uname -s) (Windows: not yet)" >&2; exit 1 ;;
esac
scripts/sdl.sh >/dev/null
sdl=$(cd ../.tools && pwd)/sdl2-2.32.10/bin/sdl2-config
work=../build/work/desktop
out=../build/$os
mkdir -p "$work" "$out"
python3 desktop/embed.py "$work/assets.c"
cflags="-O2 -std=c99 -ffp-contract=off -Wall -Wextra -Wno-unused-parameter"
# the objects are rebuilt when their source, a core header or this script is newer
objs=()
for src in core/cg_*.c desktop/main.c "$work/assets.c"; do
    obj=$work/$(basename "${src%.c}").o
    objs+=("$obj")
    if [[ ! -f $obj || $src -nt $obj || $0 -nt $obj ]] || [[ $src != */assets.c && -n $(find core -name '*.h' -newer "$obj") ]]; then
        cc $cflags -Icore $("$sdl" --cflags) -c "$src" -o "$obj"
    fi
done
# new file + rename: macOS kills a signed program whose file was overwritten in place
cc -o "$out/crack.new" "${objs[@]}" $("$sdl" --static-libs)
mv -f "$out/crack.new" "$out/crack"
echo "build/$os/crack"
if [[ "${1:-}" == --run ]]; then
    shift
    exec "$out/crack" "$@"
fi
