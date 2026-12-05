#!/usr/bin/env bash
# Reports which build tools are present; installs and changes nothing. Exit code 1 if a required tool is missing.
#   ok        present
#   MISSING   required (on macOS for all targets, elsewhere for the desktop app and the web pages)
#   optional  missing, needed only for what the line says
# Called by `make check-tools`.
set -uo pipefail
cd "$(dirname "$0")/.." # port/
export PATH="$HOME/.cargo/bin:$PATH" # like the other scripts
missing=0
ok() { printf '  \033[32mok\033[0m        %-18s %s\n' "$1" "${2:-}"; }
miss() { printf '  \033[31mMISSING\033[0m   %-18s %s\n' "$1" "$2"; missing=$((missing + 1)); }
opt() { printf '  \033[33moptional\033[0m  %-18s %s\n' "$1" "$2"; }
has() { command -v "$1" >/dev/null 2>&1; }
need() { if has "$1"; then ok "$1" "$(command -v "$1")"; else miss "$1" "$2"; fi; }
mac=0; [[ "$(uname)" == Darwin ]] && mac=1

echo "General"
need git "install git"
need cc "C compiler for make test (macOS: xcode-select --install)"
need curl "used by make setup and make web"
need shasum "used by make web and make setup"

echo "Rust"
want=$(sed -n 's/^channel *= *"\(.*\)"/\1/p' rust/rust-toolchain.toml)
if has rustup; then
    ok rustup "$(command -v rustup)"
    # from here: no cargo/rustc calls, they would install the pinned toolchain
    if rustup toolchain list 2>/dev/null | grep -q "^$want-"; then
        ok "Rust $want"
        if [[ $mac == 1 ]]; then
            have=$(rustup target list --installed --toolchain "$want" 2>/dev/null)
            for t in aarch64-apple-ios aarch64-apple-ios-sim; do
                if grep -qx "$t" <<<"$have"; then ok "$t"; else miss "$t" "iOS target: make setup"; fi
            done
        fi
    else
        miss "Rust $want" "make setup (or any cargo command in port/rust/ installs it)"
    fi
else
    miss rustup "make setup (macOS) or https://rustup.rs"
fi

echo "Desktop app"
need make "builds SDL2"
if [[ -x ../.tools/sdl2-2.32.10/bin/sdl2-config ]]; then ok SDL2 "$(../.tools/sdl2-2.32.10/bin/sdl2-config --version) in .tools/"
else opt SDL2 "built from source on the first make desktop (or make setup)"; fi
echo

echo "HTML version"
need python3 "serves the pages and runs the generators"
if [[ -x ../.tools/venv/bin/python ]] && v=$(../.tools/venv/bin/python -I -c 'import numpy, PIL; print("numpy", numpy.__version__, "pillow", PIL.__version__)' 2>/dev/null); then
    ok "Python packages" "$v"
else
    miss "Python packages" "numpy + pillow in .tools/venv: port/scripts/web.sh --setup (make web does it when needed)"
fi
if ! has ffmpeg; then opt ffmpeg "only when the intro 2 music changes: brew install ffmpeg (and machine68k in .tools/venv)"
elif ffmpeg -hide_banner -encoders 2>/dev/null </dev/null | grep -q libmp3lame; then ok ffmpeg "$(command -v ffmpeg)"
else opt "ffmpeg MP3" "only when the intro 2 music changes: this ffmpeg has no MP3 encoder (libmp3lame)"; fi

if [[ $mac == 1 ]]; then
    echo "iOS"
    need unzip "used by make setup"
    dev=$(xcode-select -p 2>/dev/null || true)
    if [[ "$dev" == *Xcode*.app/Contents/Developer ]]; then
        if xcodebuild -checkFirstLaunchStatus >/dev/null 2>&1; then ok Xcode "$(xcodebuild -version 2>/dev/null | head -1)"
        else miss Xcode "first-launch setup: sudo xcodebuild -runFirstLaunch"; fi
        if xcrun simctl list runtimes 2>/dev/null | grep '^iOS' | grep -qv unavailable; then
            ok "iOS simulator" "$(xcrun simctl list runtimes | grep '^iOS' | grep -v unavailable | tail -1 | sed 's/ (.*//')"
        else miss "iOS simulator" "make setup (several GB)"; fi
        if xcrun --find devicectl >/dev/null 2>&1; then ok devicectl; else opt devicectl "Xcode 15 or newer, for make ios-device"; fi
    else
        miss Xcode "install Xcode, then: sudo xcode-select -s /Applications/Xcode.app"
    fi
    if [[ -x ../.tools/xcodegen/bin/xcodegen ]]; then ok XcodeGen "$(../.tools/xcodegen/bin/xcodegen --version 2>/dev/null)"
    else miss XcodeGen "make setup"; fi
    if grep -Eq '^DEVELOPMENT_TEAM *= *[A-Z0-9]{10}' ios/Local.xcconfig 2>/dev/null; then ok "port/ios/Local.xcconfig" "signing team set"
    else opt "port/ios/Local.xcconfig" "only for make ios-device: copy port/ios/Local.xcconfig.example"; fi
fi

echo
if [[ $missing -gt 0 ]]; then echo "$missing required tool(s) missing"; exit 1; fi
echo "all required tools present"
