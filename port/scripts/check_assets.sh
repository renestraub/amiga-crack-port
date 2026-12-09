#!/usr/bin/env bash
# Regenerates all assets from their sources (tools/assets/make_*.py, pinned Python packages) and fails when the
# result differs from what is committed:
#   1. port/assets (converted/ + the edited copies in custom/): a generator or source changed without the assets
#      being regenerated and committed, or a generated file was edited by hand
#   2. the original version (converted/ only, CRACK_ORIGINAL=1, -> build/work/original/assets): its files' hashes
#      (PNGs: of their pixels) against tools/assets/original.sha256, so the faithful version stays checked when
#      custom/ changes the apps. While custom/ is empty, the list is that of port/assets.
# Called by `make check-assets` and the GitHub workflow.
#   check_assets.sh --update-original   write tools/assets/original.sha256 anew (after an intended change of the
#                                       original version; commit it with the change)
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
REF=tools/assets/original.sha256
[[ -z $(git status --porcelain -- port/assets) ]] || { echo "error: port/assets has local changes; commit or revert them first" >&2; exit 1; }

# 2. the original version (first: it does not touch port/assets); from scratch, so no file of an earlier run stays
rm -rf build/work/original/assets build/work/original/stamps
CRACK_ORIGINAL=1 port/scripts/web.sh --all-assets
sums=build/work/original/assets.sha256 # PNGs by their pixels (assetlib.py content_sums)
.buildtools/venv/bin/python -I tools/assets/assetlib.py --sums build/work/original/assets >"$sums"
if [[ ${1:-} == --update-original ]]; then
    cp "$sums" "$REF"
    echo "$REF written"
elif ! diff -u "$REF" "$sums"; then
    echo "error: the original version's assets differ from $REF (above: - expected, + now)." >&2
    echo "       If the change is intended: port/scripts/check_assets.sh --update-original and commit $REF" >&2
    exit 1
fi

# 1. port/assets
port/scripts/web.sh --all-assets
changed=$(git status --porcelain -- port/assets)
if [[ $changed ]]; then
    echo "error: the regenerated assets differ from the committed ones:" >&2
    echo "$changed" >&2
    exit 1
fi
echo "port/assets: the committed files match their sources; the original version matches $REF"
