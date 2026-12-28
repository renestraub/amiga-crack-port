#!/usr/bin/env bash
# The macOS app: build/macos/Crack.app (the desktop app of scripts/desktop.sh, universal arm64 + x86_64, macOS 11+)
# and, with --dmg, the disk image to hand out (the app and an alias of /Applications to drag it onto).
#   port/scripts/macos_app.sh                     build/macos/Crack.app
#   port/scripts/macos_app.sh --dmg FILE.dmg      and the disk image
# Unsigned by default (ad-hoc: runs on this Mac; on another one macOS blocks the first start). Signed and notarized
# when the environment names the keys (the GitHub workflow on a tag or a manual run; or by hand with the certificate
# in the login keychain):
#   CRACK_SIGN_IDENTITY   the codesign identity, e.g. "Developer ID Application" (a part of the certificate's name)
#   CRACK_SIGN_KEYCHAIN   the keychain holding it (optional; default: the search list)
#   CRACK_TEAM_ID         optional: the signature must carry this team
#   CRACK_NOTARY_KEY      the App Store Connect API key (.p8 file), with CRACK_NOTARY_KEY_ID and CRACK_NOTARY_ISSUER:
#                         the app and the disk image are notarized and the tickets stapled (needs the identity)
# Signed: hardened runtime, secure timestamp, no entitlements (the game needs none). Called by `make macos-app`.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
[[ $(uname -s) == Darwin ]] || { echo "macOS only" >&2; exit 1; }
dmg=
if [[ ${1:-} == --dmg ]]; then
    dmg=${2:?--dmg needs a file}
    [[ $dmg == /* ]] || dmg=$(cd .. && pwd)/$dmg # relative to the repository root, as make runs it
fi
BUNDLE_ID=ing.straub.crack # René 2026-12-27: his domain straub.ing; the same id as the iOS app
identity=${CRACK_SIGN_IDENTITY:-}
notary=${CRACK_NOTARY_KEY:-}
[[ ! $notary || $identity ]] || { echo "CRACK_NOTARY_KEY needs CRACK_SIGN_IDENTITY" >&2; exit 1; }

scripts/desktop.sh
bin=../build/macos/crack
{ lipo "$bin" -verify_arch arm64 && lipo "$bin" -verify_arch x86_64; } || { echo "$bin: not universal" >&2; exit 1; }
version=$(scripts/version.sh)

# the bundle, made new beside the old one and swapped in (a running old app keeps its files)
app=../build/macos/Crack.app
rm -rf "$app.new"
mkdir -p "$app.new/Contents/MacOS" "$app.new/Contents/Resources"
cp "$bin" "$app.new/Contents/MacOS/crack"
iconutil -c icns ../build/work/icons/Crack.iconset -o "$app.new/Contents/Resources/Crack.icns"
python3 -I ../tools/assets/make_mac_credits.py "$app.new/Contents/Resources/About.plist" # the About window's texts
cat >"$app.new/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>        <string>en</string>
    <key>CFBundleDisplayName</key>              <string>Crack</string>
    <key>CFBundleExecutable</key>               <string>crack</string>
    <key>CFBundleIconFile</key>                 <string>Crack</string>
    <key>CFBundleIdentifier</key>               <string>$BUNDLE_ID</string>
    <key>CFBundleInfoDictionaryVersion</key>    <string>6.0</string>
    <key>CFBundleName</key>                     <string>Crack</string>
    <key>CFBundlePackageType</key>              <string>APPL</string>
    <key>CFBundleShortVersionString</key>       <string>$(scripts/version.sh --short)</string>
    <key>CFBundleVersion</key>                  <string>$(scripts/version.sh --build)</string>
    <key>CFBundleGetInfoString</key>            <string>Crack $version</string>
    <key>NSHumanReadableCopyright</key>         <string>© 1988–95 René Straub · Port: MIT License</string>
    <key>LSApplicationCategoryType</key>        <string>public.app-category.arcade-games</string>
    <key>LSMinimumSystemVersion</key>           <string>11.0</string>
    <key>NSHighResolutionCapable</key>          <true/>
    <key>NSSupportsAutomaticGraphicsSwitching</key> <true/>
</dict>
</plist>
EOF
plutil -lint -s "$app.new/Contents/Info.plist"
rm -rf "$app"
mv "$app.new" "$app"

# sign FILE: with the identity (hardened runtime, timestamp), else ad-hoc
sign() {
    if [[ $identity ]]; then
        codesign --force --options runtime --timestamp -s "$identity" ${CRACK_SIGN_KEYCHAIN:+--keychain "$CRACK_SIGN_KEYCHAIN"} "$1"
        if [[ ${CRACK_TEAM_ID:-} ]]; then
            local team
            team=$(codesign -dv "$1" 2>&1 | sed -n 's/^TeamIdentifier=//p')
            [[ $team == "$CRACK_TEAM_ID" ]] || { echo "$1: signed by team '$team', not $CRACK_TEAM_ID" >&2; exit 1; }
        fi
    else
        codesign --force -s - "$1"
    fi
}

# notarize FILE: submit (.zip / .dmg), wait, fail with Apple's log unless accepted
notarize() {
    local out id status
    echo "notarizing ${1##*/}: waiting for Apple (usually minutes; a new account's first ones up to hours) ..."
    out=$(xcrun notarytool submit "$1" --key "$notary" --key-id "${CRACK_NOTARY_KEY_ID:?}" \
        --issuer "${CRACK_NOTARY_ISSUER:?}" --wait --output-format json) || true
    id=$(python3 -I -c 'import json,sys; print(json.loads(sys.argv[1]).get("id",""))' "$out" 2>/dev/null || true)
    status=$(python3 -I -c 'import json,sys; print(json.loads(sys.argv[1]).get("status",""))' "$out" 2>/dev/null || true)
    echo "notarization of ${1##*/}: ${status:-failed} ${id:+(id $id)}"
    if [[ $status != Accepted ]]; then
        echo "$out" >&2
        [[ $id ]] && xcrun notarytool log "$id" --key "$notary" --key-id "$CRACK_NOTARY_KEY_ID" \
            --issuer "$CRACK_NOTARY_ISSUER" >&2 || true
        exit 1
    fi
}

sign "$app"
codesign --verify --strict --verbose=1 "$app"
if [[ $notary ]]; then # the app on its own first: its stapled ticket lets it start offline once copied out
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    ditto -c -k --keepParent "$app" "$work/Crack.zip"
    notarize "$work/Crack.zip"
    xcrun stapler staple -q "$app"
    xcrun stapler validate -q "$app"
    spctl --assess --type execute --verbose=1 "$app"
fi
echo "build/macos/Crack.app $version${identity:+, signed}${notary:+, notarized}"

[[ $dmg ]] || exit 0
stage=$(mktemp -d)
trap 'rm -rf "$stage" ${work:+"$work"}' EXIT
cp -R "$app" "$stage/"
ln -s /Applications "$stage/Applications"
mkdir -p "$(dirname "$dmg")"
rm -f "$dmg"
hdiutil create -quiet -volname Crack -srcfolder "$stage" -fs HFS+ -format UDZO "$dmg"
[[ $identity ]] && sign "$dmg"
if [[ $notary ]]; then
    notarize "$dmg"
    xcrun stapler staple -q "$dmg"
    xcrun stapler validate -q "$dmg"
    spctl --assess --type open --context context:primary-signature --verbose=1 "$dmg"
fi
echo "${dmg#"$(cd .. && pwd)/"}${identity:+, signed}${notary:+, notarized}"
