#!/usr/bin/env bash
# Builds a test tool of port/core/test (headless, flow_trace, flow_test, ios_bridge_test, levelbot, replay) for this machine:
# its .c file + the C core + the built-in data -> build/work/ctools/<name>; prints the path.
#   port/scripts/ctool.sh headless            build
#   port/scripts/ctool.sh headless --run ...  build and run with the arguments
#   CBUILD_SANITIZE=1 port/scripts/ctool.sh ...   the same with the sanitizers -> build/work/ctools-asan/<name>
set -euo pipefail
cd "$(dirname "$0")/.." # port/
# shellcheck source-path=SCRIPTDIR source=cbuild.sh
source scripts/cbuild.sh
name=$1; shift
cbuild_core
out=../build/work/ctools
[[ -n $SANITIZE_FLAGS ]] && out=../build/work/ctools-asan
mkdir -p "$out"
extra=()
[[ $name == ios_bridge_test ]] && extra=(ios/CrackCore/crack.c) # the iOS bridge, tested on the Mac
objs=()
for src in "core/test/$name.c" ${extra[@]+"${extra[@]}"}; do
    obj=$out/$(basename "${src%.c}").o
    objs+=("$obj")
    cbuild_obj "$src" "$obj" -Iios/CrackCore
done
# shellcheck disable=SC2086 # SANITIZE_FLAGS: a list of flags (or none), split on purpose
cc $SANITIZE_FLAGS -o "$out/$name" "${objs[@]}" "${CORE_OBJS[@]}" -lm -lpthread
if [[ "${1:-}" == --run ]]; then
    shift
    exec "$out/$name" "$@"
fi
echo "build/work/${out##*/}/$name"
