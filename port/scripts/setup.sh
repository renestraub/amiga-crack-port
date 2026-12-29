#!/usr/bin/env bash
# One-time setup of the build tools (macOS), safe to run again: installs only what is missing.
#   Xcode            must be installed by hand (App Store / developer.apple.com); checked here
#   XcodeGen         generates ios/Crack.xcodeproj from ios/project.yml (pinned release in .buildtools/, no Homebrew)
#   iOS simulator    downloaded with xcodebuild if no iOS runtime is installed (several GB)
#   Python venv      .buildtools/venv with numpy + pillow for the HTML page generators (scripts/web.sh)
#   SDL2             built from source into .buildtools/ for the desktop app (scripts/sdl.sh, pinned, no Homebrew)
#   wasi-sdk         clang + wasm-ld for the web version on WebAssembly (scripts/wasi.sh, pinned release in .buildtools/)
#   Amiga tools      vasm, vlink, vbcc built from pinned sources into .buildtools/ (scripts/amiga_tools.sh)
#   vAmiga core      + vbench for make amiga-bench (scripts/vamiga.sh; pinned source, CMake; not in CI)
#   lint tools       ShellCheck, Cppcheck, pyflakes for make lint (scripts/lint_tools.sh; pinned; not in CI)
# Used by `make setup` and by the GitHub workflow.
set -euo pipefail
cd "$(dirname "$0")/.." # port/

say() { printf '\033[1m==> %s\033[0m\n' "$*"; }
fail() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }

[[ "$(uname)" == Darwin ]] || fail "the iOS build needs macOS (the desktop app builds anywhere with cc and make: make desktop-build)"

say "Xcode"
dev=$(xcode-select -p 2>/dev/null || true)
[[ "$dev" == *Xcode*.app/Contents/Developer ]] || fail "Xcode not selected (xcode-select -p = '${dev:-none}'). Install Xcode, then: sudo xcode-select -s /Applications/Xcode.app"
xcodebuild -checkFirstLaunchStatus >/dev/null 2>&1 || fail "Xcode needs its first-launch setup: sudo xcodebuild -runFirstLaunch (accepts the license)"
xcodebuild -version | sed -n 1p # sed reads all: head would end the pipe early (SIGPIPE under pipefail)

say "Python for the HTML page generators"
scripts/web.sh --setup

say "SDL2 for the desktop app"
scripts/sdl.sh

say "wasi-sdk for the web version (WebAssembly)"
scripts/wasi.sh

say "Amiga tools (vasm, vlink, vbcc)"
scripts/amiga_tools.sh

if [[ -z ${CI:-} ]]; then   # not in CI: no Kickstart there, and the core build takes minutes
    say "vAmiga core + vbench for the Amiga frame bench (make amiga-bench)"
    scripts/vamiga.sh
    say "Static checkers for make lint (ShellCheck, Cppcheck, pyflakes)"
    scripts/lint_tools.sh
fi

say "XcodeGen"
# pinned release, kept in the project (.buildtools/, git-ignored): no Homebrew needed, same version on every machine.
# Bump on purpose: new version + its sha256 (shasum -a 256 xcodegen.zip).
XCODEGEN_VERSION=2.46.0
XCODEGEN_SHA256=4d9e34b62172d645eed6457cac13fc222569974098ef4ee9c3368bedf0196806
xcg=../.buildtools/xcodegen-$XCODEGEN_VERSION
if [[ ! -x $xcg/bin/xcodegen ]]; then
    tmp=$(mktemp -d)
    curl -sSfL -o "$tmp/xcodegen.zip" "https://github.com/yonaskolb/XcodeGen/releases/download/$XCODEGEN_VERSION/xcodegen.zip"
    echo "$XCODEGEN_SHA256  $tmp/xcodegen.zip" | shasum -a 256 -c --quiet - || fail "xcodegen.zip checksum mismatch"
    unzip -q "$tmp/xcodegen.zip" -d "$tmp"
    mkdir -p ../.buildtools && rm -rf "$xcg" && mv "$tmp/xcodegen" "$xcg"
    rm -rf "$tmp"
fi
ln -sfn "xcodegen-$XCODEGEN_VERSION" ../.buildtools/xcodegen # scripts call .buildtools/xcodegen/bin/xcodegen
../.buildtools/xcodegen/bin/xcodegen --version

say "iOS simulator"
if ! grep -q '^iOS' <<<"$(xcrun simctl list runtimes 2>/dev/null)"; then   # (not a pipe: grep -q ending it early fails it under pipefail)
    echo "no iOS simulator runtime installed: downloading (several GB) ..."
    xcodebuild -downloadPlatform iOS
fi
xcrun simctl list runtimes | grep '^iOS'

if [[ -f ios/project.yml ]]; then
    say "Xcode project"
    (cd ios && ../../.buildtools/xcodegen/bin/xcodegen generate --quiet)
    echo "port/ios/Crack.xcodeproj generated"
fi

say "setup done: make test, make desktop-run, make ios-build"
