#!/usr/bin/env bash
# The host tests of the C core (make test): the screens and the flow (core/test/flow_test.c), the iOS app's C
# interface (core/test/ios_bridge_test.c, run on this machine) and, v2, the Amiga version's disk writing (MFM track
# encoder and hall of fame copies: amiga/test/disksave_test.c, built for the host with the sanitizers where cc has
# them); flow_test and ios_bridge_test run a second time with the sanitizers. Needs cc and python3.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
scripts/ctool.sh flow_test --run
scripts/ctool.sh ios_bridge_test --run
# the same two with AddressSanitizer + UndefinedBehaviorSanitizer (stop at the first report), where cc has them
if echo 'int main(void){return 0;}' | cc -fsanitize=address,undefined -x c - -o /dev/null 2>/dev/null; then
    CBUILD_SANITIZE=1 scripts/ctool.sh flow_test --run >/dev/null
    CBUILD_SANITIZE=1 scripts/ctool.sh ios_bridge_test --run >/dev/null
    echo "sanitizers: flow_test, ios_bridge_test clean"
else
    echo "sanitizers: not available in cc, skipped"
fi
out=../build/work/test
mkdir -p "$out"
src=(amiga/test/disksave_test.c amiga/game/mfm.c amiga/game/hilist.c)
flags=(-std=c99 -O2 -Wall -Wextra -Werror -pedantic -Icore -Iamiga/game)
cc "${flags[@]}" -fsanitize=address,undefined "${src[@]}" -o "$out/disksave_test" 2>/dev/null \
    || cc "${flags[@]}" "${src[@]}" -o "$out/disksave_test"
"$out/disksave_test"
