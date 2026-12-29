#!/usr/bin/env bash
# A release (or pre-release) of v2, made on the Mac: builds and checks everything, publishes the Apple parts itself and
# leaves the Linux parts to the GitHub workflow (René 2026-12-27: GitHub's macOS runners queue too long).
#   port/scripts/release.sh 2.0.0-beta.1             the release v2.0.0-beta.1   (make release VERSION=2.0.0-beta.1)
#   port/scripts/release.sh 2.0.0-beta.1 --dry-run   everything but publishing: any branch, the tag removed at the end
# Steps, stopping at the first error (the local tag is then removed again, nothing is published):
#   1. checks: on v2, equal to origin/v2, tracked files clean, the version valid and above every tag, the tag and its
#      GitHub release not there yet, the keys there (both certificates in the keychain, the files of the key file)
#   2. the tag vVERSION, annotated, local only: from here every build carries the version (port/scripts/version.sh)
#   3. make clean, build, test, check-assets, converted (converted/ unchanged), as the workflow's macOS job; then the
#      downloads in build/release/VERSION/: crack-VERSION.adf, -web.zip, -macos.dmg (signed + notarized)
#   4. publish: the iOS app to TestFlight (ios_release.sh --upload: first, Apple may refuse it), a GitHub draft release
#      with the downloads, the tag pushed. The workflow then builds the Linux downloads (AppImage, Flatpak), adds them to
#      the draft and publishes it (job "release"; a pre-release marked as one).
# The keys come from a file outside the repository, ${CRACK_RELEASE_ENV:-~/.config/crack/release.env} (shell syntax):
#   CRACK_IOS_PROFILE=/path/Crack_App_Store.mobileprovision    the App Store profile (ios_release.sh)
#   CRACK_NOTARY_KEY=/path/AuthKey_XXXXXXXXXX.p8                the App Store Connect API key: notarization + upload
#   CRACK_NOTARY_KEY_ID=XXXXXXXXXX
#   CRACK_NOTARY_ISSUER=xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx
#   CRACK_TEAM_ID=XXXXXXXXXX                                    optional: the signatures must carry this team
# Needs: make setup, gh (logged in), Xcode 26+ (App Store Connect), the Developer ID Application and Apple
# Distribution certificates in the login keychain. docs/BUILD.md "Making a release".
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root
fail() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }
step() { printf '\n\033[1m==> %s\033[0m\n' "$*"; }
[[ $(uname -s) == Darwin ]] || fail "macOS only"

version=''
dry=''
for a in "$@"; do
    case $a in
        --dry-run) dry=1 ;;
        -*) fail "unknown option $a" ;;
        *) version=$a ;;
    esac
done
[[ $version ]] || fail "usage: release.sh VERSION [--dry-run]   (VERSION e.g. 2.0.0, 2.0.0-beta.1, 2.0.0-rc.1)"
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(-(beta|rc)\.[0-9]+)?$ ]] ||
    fail "$version: not X.Y.Z, X.Y.Z-beta.N or X.Y.Z-rc.N"
tag=v$version
# a check that a dry run only reports (it may run on a feature branch)
check() { if [[ $dry ]]; then printf '\033[33mdry run, would stop:\033[0m %s\n' "$*"; else fail "$*"; fi; }

env=${CRACK_RELEASE_ENV:-$HOME/.config/crack/release.env}
[[ -f $env ]] || fail "$env missing: the key file (see the header of port/scripts/release.sh)"
# shellcheck disable=SC1090
source "$env"
export CRACK_IOS_PROFILE CRACK_NOTARY_KEY CRACK_NOTARY_KEY_ID CRACK_NOTARY_ISSUER CRACK_TEAM_ID

step "checks"
git fetch --quiet --tags origin
branch=$(git branch --show-current)
[[ $branch == v2 ]] || check "on '$branch': releases are made from v2"
[[ $(git rev-parse HEAD) == "$(git rev-parse origin/v2)" ]] || check "HEAD is not origin/v2 (pull, or push the work first)"
[[ -z $(git status --porcelain --untracked-files=no) ]] || check "tracked files have changes"
! git rev-parse -q --verify "refs/tags/$tag" >/dev/null || fail "tag $tag exists here (git tag -d $tag if it is a leftover)"
! git ls-remote --exit-code --tags origin "refs/tags/$tag" >/dev/null || fail "tag $tag is on GitHub already"
gh auth status >/dev/null 2>&1 || fail "gh is not logged in (gh auth login)"
! gh release view "$tag" >/dev/null 2>&1 || fail "GitHub has a release $tag already (a draft left over? gh release delete $tag)"
# SemVer order (2.0.0-beta.2 < 2.0.0-rc.1 < 2.0.0): above every version tag
last=$(git tag --list 'v[0-9]*.[0-9]*.[0-9]*' | python3 -I -c '
import re, sys
def key(t):
    m = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)(?:-(beta|rc)\.(\d+))?", t.strip())
    if not m: return None
    pre = (2, 0) if not m[4] else ({"beta": 0, "rc": 1}[m[4]], int(m[5]))
    return (int(m[1]), int(m[2]), int(m[3])) + pre
new = key("v" + sys.argv[1])
tags = [t for t in sys.stdin if key(t)]
top = max(tags, key=key).strip() if tags else ""
print(top if top and key(top) >= new else "")' "$version")
[[ -z $last ]] || fail "$version is not above the tag $last"
ids=$(security find-identity -v -p codesigning)
grep -q '"Developer ID Application' <<<"$ids" || fail "no Developer ID Application certificate in the keychain"
grep -q '"Apple Distribution' <<<"$ids" || fail "no Apple Distribution certificate in the keychain"
[[ -f ${CRACK_IOS_PROFILE:-} ]] || fail "CRACK_IOS_PROFILE: no profile file ($env)"
[[ -f ${CRACK_NOTARY_KEY:-} && ${CRACK_NOTARY_KEY_ID:-} && ${CRACK_NOTARY_ISSUER:-} ]] ||
    fail "CRACK_NOTARY_KEY (file), CRACK_NOTARY_KEY_ID, CRACK_NOTARY_ISSUER: missing ($env)"
xcode=$(xcodebuild -version | sed -n 1p)
[[ $xcode =~ ^Xcode\ ([0-9]+) && ${BASH_REMATCH[1]} -ge 26 ]] || fail "$xcode: App Store Connect needs Xcode 26 or newer"
echo "Crack $version from $branch $(git rev-parse --short HEAD), $xcode${dry:+ (dry run)}"

# the local tag; removed again unless the release went out (a dry run always)
published=
cleanup() { [[ $published ]] || { git tag -d "$tag" >/dev/null 2>&1 && echo "tag $tag removed again"; } || true; }
trap cleanup EXIT
git tag -a "$tag" -m "Crack $version"

step "build and check everything"
make clean
make build
make test
make check-assets
make converted
[[ -z $(git status --porcelain converted/) ]] || fail "make converted changed converted/"
v=$(port/scripts/version.sh)
[[ $v == "$version" ]] || check "the build's version is $v, not $version"

step "downloads"
out=build/release/$version
mkdir -p "$out"
cp build/amiga/crack.adf "$out/crack-$version.adf"
(cd build && ditto -c -k --keepParent web "../$out/crack-$version-web.zip")
CRACK_SIGN_IDENTITY="Developer ID Application" port/scripts/macos_app.sh --dmg "$out/crack-$version-macos.dmg"
ls -l "$out"

if [[ $dry ]]; then
    step "iOS app (dry run: built, not uploaded)"
    port/scripts/ios_release.sh
    step "dry run done: nothing published ($out)"
    exit 0
fi

step "publish: iOS app to TestFlight"
port/scripts/ios_release.sh --upload
step "publish: GitHub draft release $tag"
pre=()
[[ $version == *-* ]] && pre=(--prerelease)
gh release create "$tag" "$out"/* --draft --target "$(git rev-parse HEAD)" --title "Crack $version" \
    --generate-notes ${pre[@]+"${pre[@]}"}
step "publish: push the tag"
git push origin "$tag"
published=1
repo=$(gh repo view --json nameWithOwner --jq .nameWithOwner)
echo
echo "pushed $tag. The workflow builds the Linux downloads and publishes the draft:"
echo "  https://github.com/$repo/actions        https://github.com/$repo/releases"
echo "  TestFlight: App Store Connect -> the app -> TestFlight (build $(port/scripts/version.sh --build), after Apple's processing)"
