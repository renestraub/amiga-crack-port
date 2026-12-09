#!/usr/bin/env bash
# Checks the assets (tools/assets/make_*.py, pinned Python packages; the assets are not in git):
#   1. the original version (converted/ only, CRACK_ORIGINAL=1, -> build/original/assets), made from scratch: its
#      files' hashes (PNGs: of their pixels) must match tools/assets/original.sha256. A generator or converted file
#      that changes the faithful version is noticed, also while custom/ changes the default version.
#   2. the default version (converted/ + the edited copies in custom/, -> build/assets) is made from scratch too:
#      the copies pass their checks and every generator runs.
# Called by `make check-assets` and the GitHub workflow.
#   check_assets.sh --update-original   write tools/assets/original.sha256 anew (after an intended change of the
#                                       original version; commit it with the change)
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
REF=tools/assets/original.sha256

# 1. the original version, from scratch (no file of an earlier run stays)
rm -rf build/original/assets build/work/original/stamps
CRACK_ORIGINAL=1 port/scripts/web.sh --all-assets
sums=build/work/original/assets.sha256 # PNGs by their pixels (assetlib.py content_sums)
.buildtools/venv/bin/python -I tools/assets/assetlib.py --sums build/original/assets >"$sums"
if [[ ${1:-} == --update-original ]]; then
    cp "$sums" "$REF"
    echo "$REF written"
elif ! diff -u "$REF" "$sums"; then
    echo "error: the original version's assets differ from $REF (above: - expected, + now)." >&2
    echo "       If the change is intended: port/scripts/check_assets.sh --update-original and commit $REF" >&2
    exit 1
fi

# 2. the default version
rm -rf build/assets build/work/assets
port/scripts/web.sh --all-assets
echo "assets ok: the original version matches $REF; build/assets made (converted/ + custom/)"
