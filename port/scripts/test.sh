#!/usr/bin/env bash
# The host tests of the C core (make test): the screens and the flow (core/test/flow_test.c) and the iOS app's C
# interface (core/test/ios_bridge_test.c, run on this machine). Needs cc and python3.
set -euo pipefail
cd "$(dirname "$0")/.." # port/
scripts/ctool.sh flow_test --run
scripts/ctool.sh ios_bridge_test --run
