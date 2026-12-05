#!/usr/bin/env bash
# One-time setup of the build tools (macOS), safe to run again: installs only what is missing.
#   Xcode            must be installed by hand (App Store / developer.apple.com); checked here
#   Rust             rustup; the pinned version + iOS targets come from rust/rust-toolchain.toml
#   XcodeGen         generates ios/Crack.xcodeproj from ios/project.yml (pinned release in .tools/, no Homebrew)
#   iOS simulator    downloaded with xcodebuild if no iOS runtime is installed (several GB)
#   Python venv      .tools/venv with numpy + pillow for the HTML page generators (scripts/web.sh)
#   SDL2             built from source into .tools/ for the desktop app (scripts/sdl.sh, pinned, no Homebrew)
# Used by `make setup` and by the GitHub workflow.
set -euo pipefail
cd "$(dirname "$0")/.." # port/

say() { printf '\033[1m==> %s\033[0m\n' "$*"; }
fail() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }

[[ "$(uname)" == Darwin ]] || fail "the iOS build needs macOS (the desktop Rust build works anywhere: cd rust && cargo build)"

say "Xcode"
dev=$(xcode-select -p 2>/dev/null || true)
[[ "$dev" == *Xcode*.app/Contents/Developer ]] || fail "Xcode not selected (xcode-select -p = '${dev:-none}'). Install Xcode, then: sudo xcode-select -s /Applications/Xcode.app"
xcodebuild -checkFirstLaunchStatus >/dev/null 2>&1 || fail "Xcode needs its first-launch setup: sudo xcodebuild -runFirstLaunch (accepts the license)"
xcodebuild -version | head -1

say "Rust"
export PATH="$HOME/.cargo/bin:$PATH"
if ! command -v rustup >/dev/null; then
    curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --no-modify-path --default-toolchain none
fi
(cd rust && rustup show active-toolchain >/dev/null 2>&1 || true; cargo --version) # installs the pinned toolchain + targets
(cd rust && rustup target list --installed | tr '\n' ' '); echo

say "Python for the HTML page generators"
scripts/web.sh --setup

say "SDL2 for the desktop app"
scripts/sdl.sh

say "XcodeGen"
# pinned release, kept in the project (.tools/, git-ignored): no Homebrew needed, same version on every machine.
# Bump on purpose: new version + its sha256 (shasum -a 256 xcodegen.zip).
XCODEGEN_VERSION=2.46.0
XCODEGEN_SHA256=4d9e34b62172d645eed6457cac13fc222569974098ef4ee9c3368bedf0196806
xcg=../.tools/xcodegen-$XCODEGEN_VERSION
if [[ ! -x $xcg/bin/xcodegen ]]; then
    tmp=$(mktemp -d)
    curl -sSfL -o "$tmp/xcodegen.zip" "https://github.com/yonaskolb/XcodeGen/releases/download/$XCODEGEN_VERSION/xcodegen.zip"
    echo "$XCODEGEN_SHA256  $tmp/xcodegen.zip" | shasum -a 256 -c --quiet - || fail "xcodegen.zip checksum mismatch"
    unzip -q "$tmp/xcodegen.zip" -d "$tmp"
    mkdir -p ../.tools && rm -rf "$xcg" && mv "$tmp/xcodegen" "$xcg"
    rm -rf "$tmp"
fi
ln -sfn "xcodegen-$XCODEGEN_VERSION" ../.tools/xcodegen # scripts call .tools/xcodegen/bin/xcodegen
../.tools/xcodegen/bin/xcodegen --version

say "iOS simulator"
if ! xcrun simctl list runtimes 2>/dev/null | grep -q '^iOS'; then
    echo "no iOS simulator runtime installed: downloading (several GB) ..."
    xcodebuild -downloadPlatform iOS
fi
xcrun simctl list runtimes | grep '^iOS'

if [[ -f ios/project.yml ]]; then
    say "Xcode project"
    (cd ios && ../../.tools/xcodegen/bin/xcodegen generate --quiet)
    echo "port/ios/Crack.xcodeproj generated"
fi

say "setup done: make test, make ios-lib"
