#!/usr/bin/env bash
# The iOS app for the App Store / TestFlight: a Release archive for devices, signed with the Apple Distribution
# certificate and the App Store profile, exported as build/ios/release/Crack.ipa; with --upload sent to App Store
# Connect, where it appears in TestFlight after Apple's processing (minutes).
#   port/scripts/ios_release.sh               archive + export (checks the signing; the .ipa itself installs nowhere)
#   port/scripts/ios_release.sh --upload      and upload it (a clean working tree only: the build number is the commit
#                                             count, Apple takes each one once)
# The environment names the keys (make release reads them from ~/.config/crack/release.env; the certificate in the
# login keychain; docs/BUILD.md "Signed iOS app (TestFlight)"):
#   CRACK_IOS_PROFILE     the App Store provisioning profile (.mobileprovision, "Crack App Store", app id ing.straub.crack)
#   CRACK_SIGN_KEYCHAIN   the keychain with the Apple Distribution certificate (optional; default: the search list)
#   CRACK_TEAM_ID         optional: the profile must belong to this team
#   CRACK_NOTARY_KEY      for --upload: the App Store Connect API key (.p8; role Developer is enough to upload), with
#                         CRACK_NOTARY_KEY_ID and CRACK_NOTARY_ISSUER (the same key as the macOS notarization)
#   DEVELOPER_DIR         the Xcode to use: App Store Connect takes only builds with the iOS 26 SDK or newer (Xcode 26+)
# Version (port/scripts/version.sh): CFBundleShortVersionString = --short (a pre-release tag v2.0.0-beta.1 -> 2.0.0),
# CFBundleVersion = --build. Called by `make ios-release` (UPLOAD=1: --upload) and port/scripts/release.sh.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
fail() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }
[[ $(uname -s) == Darwin ]] || fail "macOS only"
upload=
[[ ${1:-} == --upload ]] && upload=1

BUNDLE_ID=ing.straub.crack # René 2026-12-27; the macOS app's too
profile=${CRACK_IOS_PROFILE:-}
[[ -f $profile ]] || fail "CRACK_IOS_PROFILE: the App Store provisioning profile (.mobileprovision) is missing"
if [[ $upload ]]; then
    [[ -f ${CRACK_NOTARY_KEY:-} && ${CRACK_NOTARY_KEY_ID:-} && ${CRACK_NOTARY_ISSUER:-} ]] ||
        fail "--upload needs CRACK_NOTARY_KEY (.p8 file), CRACK_NOTARY_KEY_ID and CRACK_NOTARY_ISSUER"
    [[ -z $(git status --porcelain --untracked-files=no) ]] || fail "--upload: tracked files have changes (the build number would repeat)"
fi
xcode=$(xcodebuild -version | sed -n 1p)
[[ $xcode =~ ^Xcode\ ([0-9]+) && ${BASH_REMATCH[1]} -ge 26 ]] ||
    fail "$xcode: App Store Connect needs Xcode 26 or newer (set DEVELOPER_DIR=/Applications/Xcode_26.x.app/Contents/Developer)"
[[ -x ../.buildtools/xcodegen/bin/xcodegen ]] || fail "XcodeGen missing: run make setup"

# the profile: its uuid, name, team and app id; installed where Xcode looks for profiles (both places: Xcode 16+ and
# older), removed again at the end unless it was there before
work=$(mktemp -d)
installed=()
cleanup() { rm -rf "$work"; [[ ${#installed[@]} -eq 0 ]] || rm -f "${installed[@]}"; }
trap cleanup EXIT
security cms -D -i "$profile" >"$work/profile.plist" 2>/dev/null || fail "$profile: not a provisioning profile"
pb() { /usr/libexec/PlistBuddy -c "Print $1" "$work/profile.plist"; }
uuid=$(pb :UUID)
team=$(pb :TeamIdentifier:0)
appid=$(pb :Entitlements:application-identifier)
[[ $appid == "$team.$BUNDLE_ID" ]] || fail "profile '$(pb :Name)' is for $appid, not $team.$BUNDLE_ID"
[[ -z ${CRACK_TEAM_ID:-} || $team == "$CRACK_TEAM_ID" ]] || fail "profile of team $team, not $CRACK_TEAM_ID"
if pb :ProvisionedDevices >/dev/null 2>&1; then fail "profile '$(pb :Name)' lists devices: an Ad Hoc or development profile, not App Store Connect"; fi
for dir in "$HOME/Library/Developer/Xcode/UserData/Provisioning Profiles" "$HOME/Library/MobileDevice/Provisioning Profiles"; do
    mkdir -p "$dir"
    if [[ ! -f "$dir/$uuid.mobileprovision" ]]; then
        cp "$profile" "$dir/$uuid.mobileprovision"
        installed+=("$dir/$uuid.mobileprovision")
    fi
done
echo "$xcode, profile '$(pb :Name)' ($uuid), team $team, expires $(pb :ExpirationDate)"

# the project and its inputs, as ios_build.sh
scripts/web.sh --assets
(cd ios && ../../.buildtools/xcodegen/bin/xcodegen generate --quiet)
python3 host/embed.py ../build/work/ios/assets.c
scripts/version.sh --xcconfig ../build/work/ios/Version.xcconfig
echo "Crack $(scripts/version.sh --short) (build $(scripts/version.sh --build)), $(scripts/version.sh)"

# archive: manual signing; the settings on the command line beat Signing.xcconfig and a Local.xcconfig (the device
# build's own app id and automatic signing)
archive=../build/work/ios/Crack.xcarchive
rm -rf "$archive"
xcodebuild -project ios/Crack.xcodeproj -scheme Crack -configuration Release -destination 'generic/platform=iOS' \
    -derivedDataPath ../build/work/xcode-release -archivePath "$archive" -quiet archive \
    PRODUCT_BUNDLE_IDENTIFIER=$BUNDLE_ID DEVELOPMENT_TEAM="$team" CODE_SIGN_STYLE=Manual \
    CODE_SIGN_IDENTITY="Apple Distribution" PROVISIONING_PROFILE_SPECIFIER="$uuid" \
    ${CRACK_SIGN_KEYCHAIN:+OTHER_CODE_SIGN_FLAGS="--keychain $CRACK_SIGN_KEYCHAIN"}

# export DESTINATION: the options for xcodebuild -exportArchive (export = an .ipa here, upload = to App Store Connect)
options() {
    cat >"$work/export.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>method</key>                           <string>app-store-connect</string>
    <key>destination</key>                      <string>$1</string>
    <key>teamID</key>                           <string>$team</string>
    <key>signingStyle</key>                     <string>manual</string>
    <key>signingCertificate</key>               <string>Apple Distribution</string>
    <key>provisioningProfiles</key>
    <dict><key>$BUNDLE_ID</key>                 <string>$uuid</string></dict>
    <key>manageAppVersionAndBuildNumber</key>   <false/>
    <key>uploadSymbols</key>                    <true/>
</dict>
</plist>
EOF
}
out=../build/ios/release
rm -rf "$out"
options export
xcodebuild -exportArchive -archivePath "$archive" -exportOptionsPlist "$work/export.plist" -exportPath "$out" -quiet
[[ -f $out/Crack.ipa ]] || fail "no $out/Crack.ipa"
codesign -dvv "$archive/Products/Applications/Crack.app" 2>&1 | grep -E '^(Authority=Apple Distribution|TeamIdentifier)'
echo "build/ios/release/Crack.ipa"

[[ $upload ]] || exit 0
options upload
echo "uploading to App Store Connect ..."
if ! xcodebuild -exportArchive -archivePath "$archive" -exportOptionsPlist "$work/export.plist" \
    -exportPath "$work/upload" -authenticationKeyPath "$CRACK_NOTARY_KEY" -authenticationKeyID "$CRACK_NOTARY_KEY_ID" \
    -authenticationKeyIssuerID "$CRACK_NOTARY_ISSUER" 2>&1 | tee "$work/upload.log"; then
    # the same build number again (a tag's workflow run once more): already there, nothing lost
    if grep -qiE 'redundant binary upload|has already been (used|uploaded)' "$work/upload.log"; then
        echo "build $(scripts/version.sh --build) is already on App Store Connect: not uploaded again"
        exit 0
    fi
    fail "upload failed (log above)"
fi
echo "uploaded: Crack $(scripts/version.sh --short) build $(scripts/version.sh --build); TestFlight shows it after Apple's processing"
