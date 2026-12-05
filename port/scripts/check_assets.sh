#!/usr/bin/env bash
# Regenerates all assets from their sources (port/tools/assets/make_*.py, pinned Python packages) and fails when the
# result differs from the committed port/assets: a generator or source changed without the assets being regenerated
# and committed, or a generated file was edited by hand. Called by `make check-assets` and the GitHub workflow.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
[[ -z $(git status --porcelain -- port/assets) ]] || { echo "error: port/assets has local changes; commit or revert them first" >&2; exit 1; }
port/scripts/web.sh --all-assets
changed=$(git status --porcelain -- port/assets)
if [[ $changed ]]; then
    echo "error: the regenerated assets differ from the committed ones:" >&2
    echo "$changed" >&2
    exit 1
fi
echo "port/assets: the committed files match their sources"
