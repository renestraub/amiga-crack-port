#!/usr/bin/env bash
# Packs the Linux desktop app (build/linux/crack, from `make desktop-build`) as an AppImage: one file that runs on its
# own after `chmod +x`, with a name, an icon and a menu entry for the desktop's AppImage integration.
#   port/scripts/appimage.sh    -> build/linux/crack-<version>-linux-<x86_64|arm64>.AppImage
# Linux only (the GitHub workflow, job "linux"). Needs mksquashfs (Debian: squashfs-tools) and curl.
#
# An AppImage = the AppImage runtime (a small static ELF program that mounts the rest with FUSE and starts AppRun in
# it) followed by a squashfs image of the AppDir. That is all appimagetool does; done here with mksquashfs and the
# pinned runtime (AppImage/type2-runtime), so nothing unpinned is downloaded. The program inside is build/linux/crack
# unchanged: SDL2 is linked statically, the data built in; it needs glibc 2.36 or newer, as the bare program.
# Without FUSE (containers, some minimal systems): `./crack-....AppImage --appimage-extract-and-run`, or
# APPIMAGE_EXTRACT_AND_RUN=1 in the environment.
# Bump the runtime on purpose: new release + the sha256 of each runtime file (shasum -a 256).
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root

RT_VERSION=20251108
case "$(uname -s)/$(uname -m)" in
    Linux/x86_64) rt_arch=x86_64 arch=x86_64 rt_sha=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d ;;
    Linux/aarch64) rt_arch=aarch64 arch=arm64 rt_sha=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444 ;;
    *) echo "error: AppImages are built on Linux x86_64 / aarch64 only" >&2; exit 1 ;;
esac
command -v mksquashfs >/dev/null || { echo "error: mksquashfs missing (Debian: apt install squashfs-tools)" >&2; exit 1; }
[[ -x build/linux/crack ]] || { echo "error: build/linux/crack missing (make desktop-build)" >&2; exit 1; }

# the runtime, downloaded once into .buildtools/ and checked
rt=.buildtools/appimage/runtime-$RT_VERSION-$rt_arch
mkdir -p "$(dirname "$rt")"
if [[ ! -f $rt ]]; then
    curl -sSfL -o "$rt.part" "https://github.com/AppImage/type2-runtime/releases/download/$RT_VERSION/runtime-$rt_arch"
    mv "$rt.part" "$rt"
fi
echo "$rt_sha  $rt" | shasum -a 256 -c --quiet - || { echo "error: $rt checksum mismatch" >&2; exit 1; }

# the AppDir: AppRun (the program itself), the menu entry and the icon at the top, as the AppImage format asks
v=$(port/scripts/version.sh)
app=build/linux/AppDir
rm -rf "$app"
mkdir -p "$app/usr/bin"
cp build/linux/crack "$app/usr/bin/crack"
ln -s usr/bin/crack "$app/AppRun"
cp build/linux/crack.png "$app/crack.png" # 256 x 256, from art/icon.png (port/scripts/desktop.sh)
ln -s crack.png "$app/.DirIcon"
cat >"$app/crack.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Crack
Comment=Break out the bricks with Herby Stone (Amiga, 1986)
Exec=crack
Icon=crack
Categories=Game;ArcadeGame;
Terminal=false
X-AppImage-Version=$v
EOF

out=build/linux/crack-$v-linux-$arch.AppImage
sq=build/linux/crack.squashfs
rm -f "$sq" "$out"
mksquashfs "$app" "$sq" -root-owned -noappend -comp zstd -no-progress >/dev/null
cat "$rt" "$sq" >"$out"
chmod +x "$out"
rm -rf "$sq" "$app"
echo "$out"
