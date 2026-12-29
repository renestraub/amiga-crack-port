#!/usr/bin/env bash
# Builds Crack signed for a connected iPhone/iPad, installs and launches it.
#   port/scripts/ios_device.sh                    the first paired iOS device (USB or Wi-Fi; also DEVICE=1)
#   DEVICE="My iPhone" port/scripts/ios_device.sh
#   port/scripts/ios_device.sh --start demo       arguments go to the app
#   port/scripts/ios_device.sh --build-only       build signed for the device, no install / launch
# Needs: Apple ID in Xcode (Settings -> Apple Accounts), ios/Local.xcconfig (team + app ID, see
# Local.xcconfig.example), the device paired ("Trust this computer") with Developer Mode on.
# Free Apple ID: the app runs for 7 days, then run this again. Called by `make ios-run DEVICE=...`
# (`make ios-build DEVICE=...`: --build-only).
set -euo pipefail
cd "$(dirname "$0")/.." # port/
fail() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }

build_only=""
if [[ ${1:-} == --build-only ]]; then build_only=1; shift; fi
[[ ${DEVICE:-} == 1 ]] && DEVICE="" # 1 = the first paired device

grep -Eq '^DEVELOPMENT_TEAM *= *[A-Z0-9]{10}' ios/Local.xcconfig 2>/dev/null ||
    fail "no team in port/ios/Local.xcconfig: copy port/ios/Local.xcconfig.example and fill in your Team ID and app ID"

# connected devices (devicectl, Xcode 15+): name, hardware UDID (for xcodebuild), identifier (for devicectl)
json=$(mktemp)
xcrun devicectl list devices --json-output "$json" >/dev/null 2>&1 || true
line=$(python3 -I - "$json" "${DEVICE:-}" <<'EOF'
import json, sys
path, want = sys.argv[1], sys.argv[2]
try:
    devs = json.load(open(path))["result"]["devices"]
except Exception:
    devs = []
for d in devs:
    hw, dp, cp = d.get("hardwareProperties", {}), d.get("deviceProperties", {}), d.get("connectionProperties", {})
    if hw.get("platform") != "iOS" or hw.get("reality") == "simulated" or cp.get("pairingState") != "paired":
        continue
    if want and dp.get("name") != want:
        continue
    print(f'{dp.get("name")}\t{hw.get("udid")}\t{d.get("identifier")}')
    break
EOF
)
rm -f "$json"
# shellcheck disable=SC2016 # the quotes are literal: the message shows the name in '...'
[[ -n "$line" ]] || fail "no paired iPhone/iPad found${DEVICE:+ named '$DEVICE'}: connect it by USB, unlock it, tap 'Trust this computer' (xcrun devicectl list devices)"
IFS=$'\t' read -r name udid ident <<<"$line"
echo "device: $name ($udid)"

[[ -x ../.buildtools/xcodegen/bin/xcodegen ]] || fail "XcodeGen missing: run make setup"
scripts/web.sh --assets # build/assets and the app icon's catalog (not in git): made or brought up to date first
(cd ios && ../../.buildtools/xcodegen/bin/xcodegen generate --quiet)
python3 host/embed.py ../build/work/ios/assets.c # also before the first build: Xcode plans the build with the file
scripts/version.sh --xcconfig ../build/work/ios/Version.xcconfig # version + build number (Signing.xcconfig)
# -allowProvisioningUpdates: Xcode registers the device and creates the provisioning profile (Automatic signing).
# Release: optimized Swift and C core (the simulator build, ios_build.sh, stays Debug)
xcodebuild -project ios/Crack.xcodeproj -scheme Crack -configuration Release \
    -destination "id=$udid" -derivedDataPath ../build/work/xcode -allowProvisioningUpdates -quiet build
app=../build/ios/device/Crack.app
mkdir -p ../build/ios/device
rm -rf "$app"
cp -R ../build/work/xcode/Build/Products/Release-iphoneos/Crack.app ../build/ios/device/
if [[ $build_only ]]; then echo "built: build/ios/device/Crack.app"; exit 0; fi
bundle=$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$app/Info.plist")

xcrun devicectl device install app --device "$ident" "$app"
if ! xcrun devicectl device process launch --terminate-existing --device "$ident" "$bundle" "$@"; then
    echo "installed, but not started. With a free Apple ID the first start needs your OK on the device:"
    echo "  Settings -> General -> VPN & Device Management -> your Apple ID -> Trust; then start Crack there."
fi
