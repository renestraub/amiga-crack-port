#!/usr/bin/env bash
# Builds the iOS app for the simulator, without code signing (no Apple account needed):
# build/ios/simulator/Crack.app. The Xcode project is generated from ios/project.yml
# first, the Rust core is built by the project's "Build Rust core" step. Called by `make ios-sim` and the GitHub workflow.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
[[ -x ../.tools/xcodegen/bin/xcodegen ]] || { echo "XcodeGen missing: run make setup" >&2; exit 1; }
(cd ios && ../../.tools/xcodegen/bin/xcodegen generate --quiet)
scripts/ios_lib.sh sim # also before the first build: Xcode needs the XCFramework when it plans the build
xcodebuild -project ios/Crack.xcodeproj -scheme Crack -configuration Debug \
    -destination 'generic/platform=iOS Simulator' -derivedDataPath ../build/work/xcode \
    CODE_SIGNING_ALLOWED=NO -quiet build
mkdir -p ../build/ios/simulator
rm -rf ../build/ios/simulator/Crack.app
cp -R ../build/work/xcode/Build/Products/Debug-iphonesimulator/Crack.app ../build/ios/simulator/
echo "build/ios/simulator/Crack.app"
