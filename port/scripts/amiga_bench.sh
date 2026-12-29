#!/usr/bin/env bash
# The frame bench of the Amiga version (make amiga-bench): builds the BENCH disk, runs it in the vAmiga core (vbench,
# built by port/scripts/vamiga.sh) and prints the report (port/tools/amiga/bench/report.py). With BASE the same bench
# runs on a base version too (both at once) and the report puts them side by side with the difference.
# Options (environment, as make passes them):
#   FRAMES=20000          frames to emulate (the game starts after about 400; 20,000 take about 20 s)
#   RUBBLE=1              the bench of the falling rubble (item 39): its time per frame in summary.txt, rubble*.ppm
#   LASER=1               the bench of the laser (v2): test level laser, the laser always on, the button held, three
#                         balls; summary.txt counts the frames with 2 / 3 shots in flight
#   DEMO=1                the demo instead of the game (it steers itself, a new seed each time): the logic of
#                         demo_paddle shows in the whole frame
#   AIM=1                 v2 item 71: the waiting ball on EASY (never launched, the paddle sweeps): the aim trace's
#                         logic time; AIM=2 the same on NORMAL (no trace), e.g. as BASE=build/amiga/crack_bench_aim.adf
#   ENEMY=1               the bench of the v2 enemies: test levels enemy_bench (two bats, the boulder, the mason
#                         beetle, the hawk, then the HARD cast), three balls; summary.txt counts the frames with two
#                         enemies / a wide one and the scaffold's drawings
#   STACK=1               only the stack's high-water mark of the normal game disk (build/amiga/crack.adf: intro 2,
#                         the menu, the demo, the hall of fame, no input; FRAMES default 15000), without a frame
#                         report (review guide A10; the bench disks start in the game and print it in summary.txt)
#   SNAP=f1,f2,...        save these frames as <out>/snap<f>.ppm
#   BASE=<git ref>        compare with that commit: built in a temporary worktree (build/work/bench-base-src, the
#                         tools of .buildtools/ shared); e.g. BASE=v2, BASE=HEAD (the
#                         uncommitted changes against the last commit), BASE=HEAD~1
#   BASE=<file.adf>       compare with a bench disk built before
#   KICK=<rom>            Kickstart 1.3 (default Kickstarts/kick13.rom; git-ignored, not in the repository)
# Output: build/work/bench[-rubble|-laser|-demo|-aim|-enemy]/ (summary.txt = vbench's own summary, report.txt, frames.csv, sections.csv,
# worst1..3.ppm, snap<f>.ppm), the base run in build/work/bench[...]-base/.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root

FRAMES_SET=${FRAMES:-}
FRAMES=${FRAMES:-20000}
RUBBLE=${RUBBLE:-}
[[ $RUBBLE == 0 ]] && RUBBLE=""
DEMO=${DEMO:-}
[[ $DEMO == 0 ]] && DEMO=""
LASER=${LASER:-}
[[ $LASER == 0 ]] && LASER=""
AIM=${AIM:-}
[[ $AIM == 0 ]] && AIM=""
ENEMY=${ENEMY:-}
[[ $ENEMY == 0 ]] && ENEMY=""
SNAP=${SNAP:-}
BASE=${BASE:-}
KICK=${KICK:-Kickstarts/kick13.rom}
PY=.buildtools/venv/bin/python
[[ -x $PY ]] || PY=python3

[[ -f $KICK ]] || { echo "error: no Kickstart 1.3 at $KICK (git-ignored; put your kick13.rom there or set KICK=)" >&2; exit 1; }

if [[ ${STACK:-} && ${STACK:-} != 0 ]]; then   # the normal disk: vbench finds no timing colours there (exit 1), only the stack counts
    vbench=$(port/scripts/vamiga.sh | tail -1)
    port/scripts/amiga.sh >/dev/null
    out=build/work/bench-stack
    rm -rf "$out" && mkdir -p "$out"
    "$vbench" "$KICK" build/amiga/crack.adf "${FRAMES_SET:-15000}" "$out" > "$out/summary.txt" 2>&1 || true
    grep -m1 '^stack:' "$out/summary.txt" || { cat "$out/summary.txt" >&2; echo "error: no stack line from vbench" >&2; exit 1; }
    exit 0
fi

suffix=${RUBBLE:+_rubble}${LASER:+_laser}${DEMO:+_demo}${AIM:+_aim}${ENEMY:+_enemy}
out=build/work/bench${suffix//_/-}
adf=build/amiga/crack_bench$suffix.adf

vbench=$(port/scripts/vamiga.sh | tail -1)   # builds the vAmiga core once (a few minutes), then only vbench
echo "bench disk: $adf"
BENCH=1 RUBBLE=$RUBBLE LASER=$LASER DEMO=$DEMO AIM=$AIM ENEMY=$ENEMY port/scripts/amiga.sh >/dev/null

base_adf=""
if [[ $BASE ]]; then
    if [[ -f $BASE ]]; then
        base_adf=$BASE
    else   # a git ref: build it in a worktree of its own
        rev=$(git rev-parse --verify --quiet "$BASE^{commit}") || { echo "error: BASE=$BASE is neither a file nor a commit" >&2; exit 1; }
        wt=build/work/bench-base-src
        git worktree remove --force "$wt" 2>/dev/null || rm -rf "$wt"
        git worktree prune
        git worktree add --detach --quiet "$wt" "$rev"
        trap 'git worktree remove --force "$wt" 2>/dev/null || true' EXIT
        ln -s "$PWD/.buildtools" "$wt/.buildtools"   # the pinned tools, not built again
        echo "base: $BASE ($(git log -1 --format='%h %s' "$rev"))"
        (cd "$wt" && BENCH=1 RUBBLE=$RUBBLE LASER=$LASER DEMO=$DEMO AIM=$AIM ENEMY=$ENEMY port/scripts/amiga.sh >/dev/null) \
            || { echo "error: the base does not build (BENCH=1 port/scripts/amiga.sh in $wt)" >&2; exit 1; }
        base_adf=$out-base.adf
        cp "$wt/build/amiga/crack_bench$suffix.adf" "$base_adf" 2>/dev/null \
            || cp "$wt/build/amiga/crack_bench.adf" "$base_adf"   # a base without that option: its plain bench disk
    fi
fi

run() {   # run <adf> <out dir>
    rm -rf "${2:?}" && mkdir -p "$2"
    "$vbench" "$KICK" "$1" "$FRAMES" "$2" ${SNAP:+"$SNAP"} > "$2/summary.txt" 2>&1 \
        || { cat "$2/summary.txt" >&2; echo "error: vbench failed on $1" >&2; return 1; }
}
echo "emulating $FRAMES frames ..."
if [[ $base_adf ]]; then
    run "$adf" "$out" & p1=$!
    run "$base_adf" "$out-base" & p2=$!
    wait $p1 && wait $p2
    "$PY" port/tools/amiga/bench/report.py "$out" "$out-base" | tee "$out/report.txt"
else
    run "$adf" "$out"
    "$PY" port/tools/amiga/bench/report.py "$out" | tee "$out/report.txt"
fi
echo "details: $out/summary.txt (micro benchmark, slowest frames), $out/report.txt, $out/*.csv, $out/worst*.ppm"
