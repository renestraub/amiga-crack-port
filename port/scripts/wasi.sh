#!/usr/bin/env bash
# Installs wasi-sdk (LLVM's WebAssembly toolkit: clang + wasm-ld) into .buildtools/wasi-sdk-<version>: the web version on
# the C core (port/web/app, built by port/tools/web/build_web.py) is compiled and linked with it, so crack.wasm does
# not depend on the Xcode version (Apple's clang has no wasm-ld). Pinned release, sha256 checked (the digests GitHub
# lists for the release files). Safe to run again: does nothing when the version is already installed.
# Bump on purpose: new version + the sha256 of each tar.gz (GitHub release page or shasum -a 256).
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root

WASI_VERSION=34.0
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64)   plat=arm64-macos  sha=9c59398106b417f8f14913380fdf0097a8cc0ff4af9eb3ce0065a859e88d49e9 ;;
    Darwin-x86_64)  plat=x86_64-macos sha=87d27fa8adc68dee59bfbf2e22a6d34ef717c34d6bf1d8af2a56fc929d9ce0eb ;;
    Linux-aarch64|Linux-arm64) plat=arm64-linux sha=f7e243dff54d60bcc576e94d6166b69f410f2500ae4a9ceef34315be10e77971 ;;
    Linux-x86_64)   plat=x86_64-linux sha=b761e3a0721dbae9c09a0059e5fdb2bf917d1b4a8a7b430fb3b5aafb0984b2c4 ;;
    *) echo "error: no wasi-sdk for $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac
prefix=$PWD/.buildtools/wasi-sdk-$WASI_VERSION

if [[ -x $prefix/bin/clang && -x $prefix/bin/wasm-ld ]]; then
    echo "wasi-sdk $WASI_VERSION: $prefix"
    exit 0
fi

src=.buildtools/src
name=wasi-sdk-$WASI_VERSION-$plat
tar=$src/$name.tar.gz
mkdir -p "$src"
if [[ ! -f $tar ]]; then
    echo "downloading $name.tar.gz (about 180 MB) ..."
    curl -sSfL -o "$tar.part" "https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-${WASI_VERSION%%.*}/$name.tar.gz"
    mv "$tar.part" "$tar"
fi
echo "$sha  $tar" | shasum -a 256 -c --quiet - || { echo "error: $tar checksum mismatch (deleted, run again)" >&2; rm -f "$tar"; exit 1; }

work=$(mktemp -d .buildtools/wasi.XXXXXX)
trap 'rm -rf "$work"' EXIT
tar -xzf "$tar" -C "$work"
rm -rf "$prefix"
mv "$work/$name" "$prefix"
"$prefix/bin/clang" --version | head -1 >/dev/null || { echo "error: $prefix/bin/clang does not run" >&2; exit 1; }
echo "wasi-sdk $WASI_VERSION: $prefix"
