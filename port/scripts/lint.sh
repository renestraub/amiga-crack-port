#!/usr/bin/env bash
# make lint: the static checks of docs/CODE_REVIEW_GUIDE.md A5 (clang --analyze on the core, host and desktop; Cppcheck
# on the core, host and Amiga code) and A14 (ShellCheck on port/scripts, pyflakes on the Python tools). The tools:
# port/scripts/lint_tools.sh (make setup outside CI; run here when one is missing). Not in CI.
# Output: build/work/lint/<tool>.txt, one line per report, and a count per tool. Exit code 1 if any tool reported
# something (the first run's reports are for René to sort: findings or accepted).
set -euo pipefail
cd "$(dirname "$0")/../.." # repository root
say() { printf '\033[1m==> %s\033[0m\n' "$*"; }

SC=.buildtools/shellcheck-0.12.0/shellcheck CPPCHECK=.buildtools/cppcheck-2.23.0/bin/cppcheck PY=.buildtools/venv/bin/python
if [[ ! -x $SC || ! -x $CPPCHECK ]] || ! $PY -I -m pyflakes --version >/dev/null 2>&1; then port/scripts/lint_tools.sh; fi
out=build/work/lint
rm -rf "$out" && mkdir -p "$out"
root=$PWD
[[ -f build/work/amiga/disk.h ]] || echo "note: build/work/amiga/disk.h missing (make amiga-build): Cppcheck sees less of port/amiga/game"

say "clang --analyze (A5): core, host, desktop"
# its .plist side files go into the output folder; the reports (text) to clang.txt
sdl=.buildtools/sdl2-2.32.10/bin/sdl2-config
[[ -x $sdl ]] || port/scripts/sdl.sh >/dev/null
read -r -a sdl_cflags <<<"$("$sdl" --cflags)"
(cd "$out" && clang --analyze -Xanalyzer -analyzer-output=text -I"$root/port/core" -I"$root/port/host" \
    -I"$root/build/work/cobj" "${sdl_cflags[@]}" "$root"/port/core/*.c "$root"/port/host/*.c "$root/port/desktop/main.c" \
    >clang.log 2>&1 || true)
grep -E '^[^ ].*: (warning|error|fatal error): ' "$out/clang.log" | sed "s|$root/||" >"$out/clang.txt" || true

say "Cppcheck (A5): core, host, Amiga"
"$CPPCHECK" --enable=warning,portability,performance --std=c99 --inline-suppr --quiet \
    --suppress=missingIncludeSystem -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)" \
    -Iport/core -Iport/host -Iport/amiga/game -Ibuild/work/amiga \
    --template='{file}:{line}: {severity}: {message} [{id}]' port/core port/host port/amiga/game 2>"$out/cppcheck.txt" || true

say "ShellCheck (A14): port/scripts"
"$SC" -f gcc port/scripts/*.sh >"$out/shellcheck.txt" || true

say "pyflakes (A14): tools, port/tools"
$PY -I -m pyflakes tools port/tools >"$out/pyflakes.txt" 2>&1 || true

total=0
for t in clang cppcheck shellcheck pyflakes; do
    n=$(grep -c . "$out/$t.txt" || true)
    printf '  %-11s %4d  %s\n' "$t" "$n" "$out/$t.txt"
    total=$((total + n))
done
[[ $total -eq 0 ]] || { echo "lint: $total reports (build/work/lint/)"; exit 1; }
echo "lint: clean"
