#!/usr/bin/env bash
# Builds the desktop app for this machine and copies it to build/macos, build/linux or build/windows.
#   port/scripts/desktop.sh           build only
#   port/scripts/desktop.sh --run     build and start; more arguments go to the app (--run --start game)
# Called by `make desktop` and `make build`.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
export PATH="$HOME/.cargo/bin:$PATH"
(cd rust && cargo build -p crack --release)
exe=crack
case "$(uname -s)" in
    Darwin) os=macos ;;
    Linux) os=linux ;;
    MINGW* | MSYS* | CYGWIN*) os=windows exe=crack.exe ;;
    *) echo "unknown system $(uname -s): the program is in build/work/cargo/release" >&2; exit 1 ;;
esac
out=../build/$os
mkdir -p "$out"
# new file + rename: macOS kills a signed program whose file was overwritten in place
cp "../build/work/cargo/release/$exe" "$out/$exe.new"
mv -f "$out/$exe.new" "$out/$exe"
echo "build/$os/$exe"
if [[ "${1:-}" == --run ]]; then
    shift
    exec "$out/$exe" "$@"
fi
