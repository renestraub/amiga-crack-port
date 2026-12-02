#!/usr/bin/env bash
# Compare the C core with the Rust core frame by frame (state trace, see trace.c / crack-core/examples/trace.rs).
#   port/core/test/compare_trace.sh [--seed N] [--frames N] [--script follow|wave] [--demo] ...
# Prints the first differing frame (both lines) or "identical".
set -euo pipefail
cd "$(dirname "$0")/../../.." # project root
W=build/work/core
mkdir -p "$W"
cc -std=c99 -O2 -Wall -Wextra -I port/core port/core/cg_game.c port/core/test/trace.c -o "$W/trace"
(cd port/rust && cargo build -q --release -p crack-core --example trace)
"$W/trace" "$@" > "$W/trace_c.txt"
build/work/cargo/release/examples/trace "$@" > "$W/trace_rust.txt"
n=$(wc -l < "$W/trace_rust.txt" | tr -d ' ')
if cmp -s "$W/trace_c.txt" "$W/trace_rust.txt"; then
    echo "identical: $n frames ($*)"
else
    line=$(cmp "$W/trace_c.txt" "$W/trace_rust.txt" | sed -n 's/.* line \([0-9]*\).*/\1/p')
    echo "DIFFERENT from frame line $line of $n ($*)"
    echo "C:    $(sed -n "${line}p" "$W/trace_c.txt")"
    echo "Rust: $(sed -n "${line}p" "$W/trace_rust.txt")"
    exit 1
fi
