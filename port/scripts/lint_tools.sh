#!/usr/bin/env bash
# The static checkers of make lint (port/scripts/lint.sh; docs/CODE_REVIEW_GUIDE.md A5, A14), pinned, in .buildtools/:
#   .buildtools/shellcheck-<version>/   ShellCheck (release binary; sha256 = the digests GitHub lists for the release files)
#   .buildtools/cppcheck-<version>/     Cppcheck, built from its source archive with CMake (the pinned one of
#                                       port/scripts/vamiga.sh on macOS, else the system's); a few minutes, once
#   pyflakes in .buildtools/venv        the Python checker (the venv of port/scripts/web.sh --setup)
# Called by make setup (not in CI: make lint does not run there). Safe to run again: installs only what is missing.
# Bump on purpose: new version + its sha256 (GitHub release page, or shasum -a 256 of the downloaded file).
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root

SHELLCHECK_VERSION=0.12.0
CPPCHECK_VERSION=2.23.0
CPPCHECK_SHA256=ea25fe22db2b8570f8a08b38ffd1d669ef08428a84e64a22089e5a9c5a1d17b6   # github.com/danmar/cppcheck/archive/refs/tags/2.23.0.tar.gz
PYFLAKES_VERSION=4.1.0

src=.buildtools/src
mkdir -p "$src"
fetch() {   # fetch <url> <file> <sha256>
    [[ -f $2 ]] || { curl -sSfL -o "$2.part" "$1" && mv "$2.part" "$2"; }
    echo "$3  $2" | shasum -a 256 -c --quiet - || { echo "error: $2 checksum mismatch (deleted, run again)" >&2; rm -f "$2"; exit 1; }
}

# --- ShellCheck
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64)   plat=darwin.aarch64 sha=c014f7e5f766d68c9ce6f2cd322f8c2b7e531dc7ad7f008b30ec76b6d606a307 ;;
    Darwin-x86_64)  plat=darwin.x86_64  sha=5d7d970bb3b1f4bbc085bb832931732628969873df9e13678cd0204ab540fc65 ;;
    Linux-aarch64|Linux-arm64) plat=linux.aarch64 sha=67c620344c90f87fe229844d537bc45499c9e6bb93efeb136d0ccf05b6f51aed ;;
    Linux-x86_64)   plat=linux.x86_64   sha=11b3672390576d2dc9d7172d52d51a90f917100b07e0f840a1a96bcc6bc9294e ;;
    *) echo "error: no ShellCheck release for $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac
sc=.buildtools/shellcheck-$SHELLCHECK_VERSION
if [[ ! -x $sc/shellcheck ]]; then
    tar=$src/shellcheck-v$SHELLCHECK_VERSION.$plat.tar.gz
    fetch "https://github.com/koalaman/shellcheck/releases/download/v$SHELLCHECK_VERSION/shellcheck-v$SHELLCHECK_VERSION.$plat.tar.gz" "$tar" "$sha"
    rm -rf "$sc" && mkdir -p "$sc"
    tar -xzf "$tar" -C "$sc" --strip-components 1
fi
echo "shellcheck $("$sc/shellcheck" --version | sed -n 's/^version: //p'): $sc"

# --- Cppcheck (no GUI, no tests, no rules: the plain command line tool)
cc=.buildtools/cppcheck-$CPPCHECK_VERSION
if [[ ! -x $cc/bin/cppcheck ]]; then
    if [[ $(uname) == Darwin ]]; then
        cmake=
        for c in .buildtools/cmake-*/CMake.app/Contents/bin/cmake; do [[ -x $c ]] && cmake=$c; done
        [[ -n $cmake ]] || { echo "error: CMake missing: run port/scripts/vamiga.sh (make setup) first" >&2; exit 1; }
    else
        cmake=$(command -v cmake) || { echo "error: cmake not found (install it with the system's package manager)" >&2; exit 1; }
    fi
    tar=$src/cppcheck-$CPPCHECK_VERSION.tar.gz
    fetch "https://github.com/danmar/cppcheck/archive/refs/tags/$CPPCHECK_VERSION.tar.gz" "$tar" "$CPPCHECK_SHA256"
    work=$(mktemp -d .buildtools/cppcheck.XXXXXX)
    trap 'rm -rf "$work"' EXIT
    tar -xzf "$tar" -C "$work" --strip-components 1
    echo "building Cppcheck $CPPCHECK_VERSION (a few minutes, once) ..."
    prefix=$PWD/$cc
    "$cmake" -S "$work" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=OFF -DBUILD_TESTS=OFF -DHAVE_RULES=OFF \
        -DCMAKE_INSTALL_PREFIX="$prefix" -DFILESDIR="$prefix/share/Cppcheck" >"$work/configure.log" 2>&1 ||
        { tail -20 "$work/configure.log" >&2; exit 1; }
    "$cmake" --build "$work/build" --target cppcheck -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)" >"$work/build.log" 2>&1 ||
        { tail -20 "$work/build.log" >&2; exit 1; }
    rm -rf "$cc"
    "$cmake" --install "$work/build" >/dev/null 2>&1
fi
echo "cppcheck $("$cc/bin/cppcheck" --version | sed 's/^Cppcheck //'): $cc"

# --- pyflakes into the generators' venv (made by web.sh --setup; again after a change of tools/requirements.txt)
[[ -x .buildtools/venv/bin/python ]] || port/scripts/web.sh --setup
if [[ "$(.buildtools/venv/bin/python -I -m pyflakes --version 2>/dev/null || true)" != "$PYFLAKES_VERSION "* ]]; then
    .buildtools/venv/bin/python -I -m pip install -q --disable-pip-version-check "pyflakes==$PYFLAKES_VERSION"
fi
echo "pyflakes $(.buildtools/venv/bin/python -I -m pyflakes --version | cut -d' ' -f1): .buildtools/venv"
