#!/usr/bin/env bash
# Reports which build tools are present; installs and changes nothing. Exit code 1 if a required tool is missing.
#   ok        present
#   MISSING   required (on macOS for all targets, elsewhere for the desktop app and the web pages)
#   optional  missing, needed only for what the line says
# Called by `make check-tools`.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1 # port/
missing=0
ok() { printf '  \033[32mok\033[0m        %-18s %s\n' "$1" "${2:-}"; }
miss() { printf '  \033[31mMISSING\033[0m   %-18s %s\n' "$1" "$2"; missing=$((missing + 1)); }
opt() { printf '  \033[33moptional\033[0m  %-18s %s\n' "$1" "$2"; }
has() { command -v "$1" >/dev/null 2>&1; }
need() { if has "$1"; then ok "$1" "$(command -v "$1")"; else miss "$1" "$2"; fi; }
mac=0; [[ "$(uname)" == Darwin ]] && mac=1

echo "General"
need git "install git"
need cc "C compiler: desktop app, make test (macOS: xcode-select --install)"
need curl "used by make setup and make web-run"
need shasum "used by make web-run and make setup"
echo
echo "Desktop app"
need make "builds SDL2"
if [[ -x ../.buildtools/sdl2-2.32.10/bin/sdl2-config ]]; then ok SDL2 "$(../.buildtools/sdl2-2.32.10/bin/sdl2-config --version) in .buildtools/"
else opt SDL2 "built from source on the first make desktop-build (or make setup)"; fi
echo

echo "HTML version"
need python3 "serves the pages and runs the generators"
if [[ -x ../.buildtools/venv/bin/python ]] && v=$(../.buildtools/venv/bin/python -I -c 'import numpy, PIL; print("numpy", numpy.__version__, "pillow", PIL.__version__)' 2>/dev/null); then
    ok "Python packages" "$v"
else
    miss "Python packages" "numpy + pillow in .buildtools/venv: port/scripts/web.sh --setup (make web-run does it when needed)"
fi
if [[ -x ../.buildtools/wasi-sdk-34.0/bin/clang && -x ../.buildtools/wasi-sdk-34.0/bin/wasm-ld ]]; then ok wasi-sdk "34.0 in .buildtools/ (web version on WebAssembly)"
else miss wasi-sdk "clang + wasm-ld for the web version on WebAssembly: make setup (port/scripts/wasi.sh)"; fi
# (here-strings, not pipes, here: a grep -q that ends a pipe early can fail it under pipefail)
if ! has ffmpeg; then opt ffmpeg "only when the intro 2 music changes: brew install ffmpeg (and machine68k in .buildtools/venv)"
elif grep -q libmp3lame <<<"$(ffmpeg -hide_banner -encoders 2>/dev/null </dev/null)"; then ok ffmpeg "$(command -v ffmpeg)"
else opt "ffmpeg MP3" "only when the intro 2 music changes: this ffmpeg has no MP3 encoder (libmp3lame)"; fi
echo
echo "Amiga version"
if [[ -x ../.buildtools/amiga/vasmm68k_mot && -x ../.buildtools/amiga/vlink && -x ../.buildtools/amiga/vbccm68k ]]; then ok "vasm, vlink, vbcc" "in .buildtools/ (links in .buildtools/amiga)"
else miss "vasm, vlink, vbcc" "make setup (port/scripts/amiga_tools.sh; make amiga-build builds them too)"; fi
echo

if [[ $mac == 1 ]]; then
    echo "iOS"
    need unzip "used by make setup"
    dev=$(xcode-select -p 2>/dev/null || true)
    if [[ "$dev" == *Xcode*.app/Contents/Developer ]]; then
        if xcodebuild -checkFirstLaunchStatus >/dev/null 2>&1; then ok Xcode "$(xcodebuild -version 2>/dev/null | head -1)"
        else miss Xcode "first-launch setup: sudo xcodebuild -runFirstLaunch"; fi
        rt=$(xcrun simctl list runtimes 2>/dev/null | grep '^iOS' | grep -v unavailable | tail -1)   # (no grep -q in a pipe: pipefail)
        if [[ -n $rt ]]; then
            ok "iOS simulator" "${rt%% (*}"
        else miss "iOS simulator" "make setup (several GB)"; fi
        if xcrun --find devicectl >/dev/null 2>&1; then ok devicectl; else opt devicectl "Xcode 15 or newer, for make ios-run DEVICE=1"; fi
    else
        miss Xcode "install Xcode, then: sudo xcode-select -s /Applications/Xcode.app"
    fi
    if [[ -x ../.buildtools/xcodegen/bin/xcodegen ]]; then ok XcodeGen "$(../.buildtools/xcodegen/bin/xcodegen --version 2>/dev/null)"
    else miss XcodeGen "make setup"; fi
    if grep -Eq '^DEVELOPMENT_TEAM *= *[A-Z0-9]{10}' ios/Local.xcconfig 2>/dev/null; then ok "port/ios/Local.xcconfig" "signing team set"
    else opt "port/ios/Local.xcconfig" "only for make ios-run DEVICE=1: copy port/ios/Local.xcconfig.example"; fi
fi

echo
if [[ $missing -gt 0 ]]; then echo "$missing required tool(s) missing"; exit 1; fi
echo "all required tools present"
