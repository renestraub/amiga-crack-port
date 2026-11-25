#!/usr/bin/env bash
# Builds the app (scripts/ios_build.sh), starts a simulator, installs and launches Crack.
#   port/scripts/ios_run.sh                     newest "iPhone NN Pro" (else the first iPhone)
#   SIM="iPhone 17" scripts/ios_run.sh     a given device (xcrun simctl list devices available)
#   port/scripts/ios_run.sh --start demo        arguments go to the app (--start intro2|menu|game|demo|hiscore|coconut)
# Called by `make ios-run`.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
scripts/ios_build.sh
app=ios/build/dd/Build/Products/Debug-iphonesimulator/Crack.app
bundle=$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$app/Info.plist")

name="${SIM:-}"
if [[ -z "$name" ]]; then
    names=$(xcrun simctl list devices available | sed -n 's/^ *\(iPhone[^(]*\) (.*/\1/p' | sed 's/ *$//')
    name=$(grep -E '^iPhone [0-9]+ Pro$' <<<"$names" | sort -V | tail -1 || true) # newest plain "iPhone NN Pro"
    [[ -n "$name" ]] || name=$(head -1 <<<"$names")
fi
[[ -n "$name" ]] || { echo "no iPhone simulator found (make setup installs one)" >&2; exit 1; }
udid=$(xcrun simctl list devices available | grep -F "    $name (" | head -1 | sed 's/.*(\([0-9A-F-]\{36\}\)).*/\1/')
[[ -n "$udid" ]] || { echo "simulator '$name' not found" >&2; exit 1; }

echo "simulator: $name ($udid)"
xcrun simctl boot "$udid" 2>/dev/null || true # already booted is fine
# show the device window: Simulator.app up to Xcode 26, DeviceHub from Xcode 27 on
open -b com.apple.iphonesimulator --args -CurrentDeviceUDID "$udid" 2>/dev/null || open -b com.apple.dt.Devices || true
xcrun simctl bootstatus "$udid" -b >/dev/null
xcrun simctl install "$udid" "$app"
xcrun simctl launch --terminate-running-process "$udid" "$bundle" "$@"
