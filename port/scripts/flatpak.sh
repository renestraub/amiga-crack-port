#!/usr/bin/env bash
# Packs the Linux desktop app (build/linux/crack, from `make desktop-build`) as a Flatpak bundle, next to the AppImage:
# one file for `flatpak install --user crack-....flatpak`, app id io.github.renestraub.Crack, with a menu entry, the
# icon and the AppStream data for the software centres.
#   port/scripts/flatpak.sh    -> build/linux/crack-<version>-linux-<x86_64|arm64>.flatpak (the only line on stdout)
# Linux only (the GitHub workflow, job "flatpak"). Needs flatpak and flatpak-builder (Debian / Ubuntu: apt install
# flatpak flatpak-builder appstream); downloads the freedesktop runtime and SDK from Flathub into the user's
# installation (~/.local/share/flatpak) once.
#
# The manifest and the files of the package are in port/desktop/flatpak/ (the manifest says what is in it and why).
# They are copied with the program and the icon into build/linux/flatpak/src/, the metainfo with the release filled
# in; flatpak-builder installs them into a repository (build/linux/flatpak/repo) and the bundle is made from it. The
# bundle names Flathub as the place of the runtime: installing it fetches the runtime from there when it is missing.
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root

id=io.github.renestraub.Crack
flathub=https://dl.flathub.org/repo/flathub.flatpakrepo
case "$(uname -s)/$(uname -m)" in
    Linux/x86_64) arch=x86_64 ;;
    Linux/aarch64) arch=arm64 ;;
    *) echo "error: Flatpaks are built on Linux x86_64 / aarch64 only" >&2; exit 1 ;;
esac
for t in flatpak flatpak-builder; do
    command -v $t >/dev/null || { echo "error: $t missing (Debian: apt install flatpak flatpak-builder appstream)" >&2; exit 1; }
done
for f in build/linux/crack build/linux/crack.png; do
    [[ -f $f ]] || { echo "error: $f missing (make desktop-build)" >&2; exit 1; }
done

v=$(port/scripts/version.sh)
date=$(git log -1 --format=%cs 2>/dev/null || date -u +%F) # the commit's date (YYYY-MM-DD)
w=build/linux/flatpak
rm -rf "$w"
mkdir -p "$w/src"
cp port/desktop/flatpak/$id.yml port/desktop/flatpak/$id.desktop "$w/src/"
type=stable
[[ ${v%%+*} == *-* ]] && type=development # a pre-release (2.0.0-beta.1, 2.0.0-rc.1+5.gabc1234)
sed -e "s|@VERSION@|$v|" -e "s|@DATE@|$date|" -e "s|@TYPE@|$type|" port/desktop/flatpak/$id.metainfo.xml >"$w/src/$id.metainfo.xml"
cp build/linux/crack "$w/src/crack"
chmod 755 "$w/src/crack" # a downloaded workflow artifact loses the executable bit
cp build/linux/crack.png "$w/src/$id.png" # 256 x 256 from art/icon.png (desktop.sh; the manifest installs it as that size)

# the runtime and SDK come from Flathub (--install-deps-from); without rofiles-fuse: no FUSE needed
flatpak remote-add --user --if-not-exists flathub "$flathub" >&2
(cd "$w" && flatpak-builder --user --install-deps-from=flathub --disable-rofiles-fuse --force-clean \
    --repo=repo build "src/$id.yml") >&2

out=build/linux/crack-$v-linux-$arch.flatpak
rm -f "$out"
flatpak build-bundle --runtime-repo="$flathub" "$w/repo" "$out" "$id" >&2
rm -rf "$w"
echo "$out"
