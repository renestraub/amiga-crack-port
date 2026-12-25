#!/usr/bin/env bash
# Builds the iOS app for the simulator, without code signing (no Apple account needed):
# build/ios/simulator/Crack.app. The Xcode project is generated from ios/project.yml
# first; the C core is part of the project, the data is written by its "Built-in data" step. Called by `make ios-build` and
# the GitHub workflow.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
[[ -x ../.buildtools/xcodegen/bin/xcodegen ]] || { echo "XcodeGen missing: run make setup" >&2; exit 1; }
scripts/web.sh --assets # build/assets and the app icon's catalog (not in git): made or brought up to date first
(cd ios && ../../.buildtools/xcodegen/bin/xcodegen generate --quiet)
python3 host/embed.py ../build/work/ios/assets.c # also before the first build: Xcode plans the build with the file
scripts/version.sh --xcconfig ../build/work/ios/Version.xcconfig # version + build number (Signing.xcconfig)
xcodebuild -project ios/Crack.xcodeproj -scheme Crack -configuration Debug \
    -destination 'generic/platform=iOS Simulator' -derivedDataPath ../build/work/xcode \
    CODE_SIGNING_ALLOWED=NO -quiet build
mkdir -p ../build/ios/simulator
rm -rf ../build/ios/simulator/Crack.app
cp -R ../build/work/xcode/Build/Products/Debug-iphonesimulator/Crack.app ../build/ios/simulator/
echo "build/ios/simulator/Crack.app"
