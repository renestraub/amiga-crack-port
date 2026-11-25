#!/usr/bin/env bash
# Checks that rust/crack-ffi/include/crack.h matches the library: compiles tests/c_smoke.c against the header,
# links the static library for this machine and runs it. Called by `make ffi-test`.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
export PATH="$HOME/.cargo/bin:$PATH"
(cd rust && cargo build -p crack-ffi --release)
out=$(mktemp -d)
libs=""
[[ "$(uname)" == Darwin ]] && libs="-framework CoreFoundation"
cc -std=c99 -Wall -Werror -I rust/crack-ffi/include rust/crack-ffi/tests/c_smoke.c ../build/work/cargo/release/libcrack_ffi.a $libs -o "$out/c_smoke" -lm -lpthread -ldl
"$out/c_smoke"
rm -rf "$out"
