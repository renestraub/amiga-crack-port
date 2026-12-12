#!/usr/bin/env bash
# Builds the Amiga cross tools from pinned sources into .buildtools/ (git-ignored), for port/scripts/amiga.sh:
#   .buildtools/vasm-2.0f/vasmm68k_mot      assembler (Motorola syntax)
#   .buildtools/vlink-0.17a/vlink           linker
#   .buildtools/vbcc-0.9i/bin/vbccm68k      C compiler for the 68000
# and links to them in .buildtools/amiga/ (vasmm68k_mot, vlink, vbccm68k): the build scripts and tests use these, so a
# version change is made only here.
# Safe to run again: does nothing when the versions are built. Needs only cc and make. Called by `make setup` and
# `make amiga-build`.
# Sources: vasm and vlink from their GitHub mirrors at a fixed commit (the authors' server sun.hasenbraten.de answered
# 403 on 2026-12-02); vbcc from www.ibaug.de, which only offers the current release under a fixed name (vbcc.tar.gz =
# 0.9i since 2026-01-11): if it is replaced, the checksum fails; then pin the new release here on purpose.
# vbcc's build asks for the host's C types (dtgen); the default answers are right on 64-bit macOS / Linux (int =
# 32 bit, long = 64 bit) and give the same dt.h as the hand-made build of 2026-12-02.
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root

VASM_VERSION=2.0f
VASM_COMMIT=a13e7e728a3dd5a9ba468bf479119e0bc23e70fd
VASM_SHA256=ac4439a853a884762f65f6dbba317d72beb7abdc243e6a4f5e02f99622c92ade
VLINK_VERSION=0.17a
VLINK_COMMIT=d78459de313df5fd850f4c240aad8b00b65526ac
VLINK_SHA256=13e167bcfee7de80c496c3671068a3052ce17dc5ba4914d60bbc4109393dff82
VBCC_VERSION=0.9i
VBCC_SHA256=67e221062b50fb590613487ec2948a00db80552e061bbe348e6eaed5b33f0af8

vasm=.buildtools/vasm-$VASM_VERSION
vlink=.buildtools/vlink-$VLINK_VERSION
vbcc=.buildtools/vbcc-$VBCC_VERSION
links() {
    mkdir -p .buildtools/amiga
    ln -sfn "../vasm-$VASM_VERSION/vasmm68k_mot" .buildtools/amiga/vasmm68k_mot
    ln -sfn "../vlink-$VLINK_VERSION/vlink" .buildtools/amiga/vlink
    ln -sfn "../vbcc-$VBCC_VERSION/bin/vbccm68k" .buildtools/amiga/vbccm68k
}
if [[ -x $vasm/vasmm68k_mot && -x $vlink/vlink && -x $vbcc/bin/vbccm68k ]]; then
    links
    echo "Amiga tools: vasm $VASM_VERSION, vlink $VLINK_VERSION, vbcc $VBCC_VERSION in .buildtools/"
    exit 0
fi

src=.buildtools/src
mkdir -p "$src"
fetch() { # fetch <url> <file> <sha256>
    if [[ ! -f $2 ]]; then
        curl -sSfL -o "$2.part" "$1"
        mv "$2.part" "$2"
    fi
    echo "$3  $2" | shasum -a 256 -c --quiet - || { echo "error: $2 checksum mismatch (deleted, run again; vbcc: a new release?)" >&2; rm -f "$2"; exit 1; }
}
jobs=$( (sysctl -n hw.ncpu || nproc) 2>/dev/null || echo 4)
work=$(mktemp -d .buildtools/amiga.XXXXXX)
trap 'rm -rf "$work"' EXIT

if [[ ! -x $vasm/vasmm68k_mot ]]; then
    tar=$src/vasm-$VASM_COMMIT.tar.gz
    fetch "https://github.com/StarWolf3000/vasm-mirror/archive/$VASM_COMMIT.tar.gz" "$tar" "$VASM_SHA256"
    tar -xzf "$tar" -C "$work"
    echo "building vasm $VASM_VERSION ..."
    make -C "$work/vasm-mirror-$VASM_COMMIT" -j"$jobs" CPU=m68k SYNTAX=mot >"$src/vasm-build.log" 2>&1 ||
        { echo "error: vasm build failed, see $src/vasm-build.log" >&2; exit 1; }
    rm -rf "$vasm"; mv "$work/vasm-mirror-$VASM_COMMIT" "$vasm"
fi

if [[ ! -x $vlink/vlink ]]; then
    tar=$src/vlink-$VLINK_COMMIT.tar.gz
    fetch "https://github.com/Leffmann/vlink/archive/$VLINK_COMMIT.tar.gz" "$tar" "$VLINK_SHA256"
    tar -xzf "$tar" -C "$work"
    echo "building vlink $VLINK_VERSION ..."
    mkdir -p "$work/vlink-$VLINK_COMMIT/objects"
    make -C "$work/vlink-$VLINK_COMMIT" -j"$jobs" >"$src/vlink-build.log" 2>&1 ||
        { echo "error: vlink build failed, see $src/vlink-build.log" >&2; exit 1; }
    rm -rf "$vlink"; mv "$work/vlink-$VLINK_COMMIT" "$vlink"
fi

if [[ ! -x $vbcc/bin/vbccm68k ]]; then
    tar=$src/vbcc-$VBCC_VERSION.tar.gz
    fetch "http://www.ibaug.de/vbcc/vbcc.tar.gz" "$tar" "$VBCC_SHA256"
    # macOS tar reports a few hard links that point to themselves (and exits 1); the files are there
    tar -xzf "$tar" -C "$work" 2>/dev/null || true
    [[ -f $work/vbcc/Makefile ]] || { echo "error: $tar did not unpack" >&2; exit 1; }
    echo "building vbcc $VBCC_VERSION ..."
    (
        cd "$work/vbcc"
        mkdir -p bin objects/m68k
        make bin/dtgen
        # the host's C types: the default answers (an empty line per question)
        for _ in $(seq 200); do echo; done | bin/dtgen machines/m68k/machine.dt objects/m68k/dt.h objects/m68k/dt.c
        make -j"$jobs" TARGET=m68k bin/vbccm68k
    ) >"$src/vbcc-build.log" 2>&1 || { echo "error: vbcc build failed, see $src/vbcc-build.log" >&2; exit 1; }
    rm -rf "$vbcc"; mv "$work/vbcc" "$vbcc"
fi
links
echo "Amiga tools: vasm $VASM_VERSION, vlink $VLINK_VERSION, vbcc $VBCC_VERSION in .buildtools/"
