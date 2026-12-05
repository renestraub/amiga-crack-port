#!/usr/bin/env bash
# Builds a test tool of port/core/test (headless, flow_trace, flow_test, ios_bridge_test) for this machine:
# its .c file + the C core + the built-in data -> build/work/ctools/<name>; prints the path.
#   port/scripts/ctool.sh headless            build
#   port/scripts/ctool.sh headless --run ...  build and run with the arguments
set -euo pipefail
cd "$(dirname "$0")/.." # port/
source scripts/cbuild.sh
name=$1; shift
cbuild_core
out=../build/work/ctools
mkdir -p "$out"
extra=()
[[ $name == ios_bridge_test ]] && extra=(ios/CrackCore/crack.c) # the iOS bridge, tested on the Mac
objs=()
for src in "core/test/$name.c" ${extra[@]+"${extra[@]}"}; do
    obj=$out/$(basename "${src%.c}").o
    objs+=("$obj")
    cbuild_obj "$src" "$obj" -Iios/CrackCore
done
cc -o "$out/$name" "${objs[@]}" "${CORE_OBJS[@]}" -lm -lpthread
if [[ "${1:-}" == --run ]]; then
    shift
    exec "$out/$name" "$@"
fi
echo "build/work/ctools/$name"
