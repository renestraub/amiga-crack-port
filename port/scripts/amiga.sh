#!/usr/bin/env bash
# New Amiga version (prototype, branch c-core): compile with vbcc + vasm + vlink into raw binaries for $1000 and put
# them on bootable ADFs (port/tools/amiga/make_adf.py).
#   build/amiga/colours.adf   boot test (colour bars)
#   build/amiga/crack.adf     the game with the C core: menu, game, demo, hall of fame (port/amiga/game, data blocks
#                             from make_gamedata.py)
#   BENCH=1: build/amiga/crack_bench.adf instead, the test bench for the frame time (make amiga-bench): straight into
#            the game, the paddle steered by the program, the bonus test row (CRACK_TEST_BONUS, default all), cheat
#            mode (no game over), time measurement on (main.c / game.c, BENCH)
#   THREEBALL=1: build/amiga/crack_threeball.adf instead, the normal game (mouse) with three balls whenever ball 1 flies
#            high (bonus 16 as a constant test load; game.c force_balls, THREEBALL)
#   HIDEMO=1: build/amiga/crack_hidemo.adf instead, straight into the hall of fame's name entry for place 99 (Herby walks
#            in, the name is typed, he jumps away), again and again (main.c, HIDEMO; for pictures with vplay)
#   RUBBLE=1: with BENCH=1, the bench of the falling rubble (item 39, game/rubble.h): *_rubble.adf
#   LASER=1: with BENCH=1, the bench of the laser (v2): the test level laser (CRACK_TEST_LEVEL, no bonus test row),
#            the laser always on and the button held (several shots in flight), three balls as always: *_laser.adf
#   ENEMY=1: with BENCH=1, the bench of the v2 enemies: the test levels enemy_bench (CRACK_TEST_LEVEL, no bonus test
#            row; two bats, the boulder, the mason beetle, the hawk, then the HARD cast), three balls: *_enemy.adf
#   DEMO=1: with BENCH=1, the bench of the demo (it steers itself, a new seed each time; main.c / game.c, BENCH_DEMO):
#            *_demo.adf
#   AIM=1: with BENCH=1, the bench of the waiting ball (v2 item 71, EASY: the aim trace every frame): the ball is never
#            launched, the paddle sweeps (stands still now and then); AIM=2 the same on NORMAL (no trace): *_aim.adf
#   FAULT="track:count[:data|sync],...": build/amiga/crack_fault.adf instead, the normal game with faked read errors (v2,
#            rawdisk.c RD_FAULT): the next `count` reads (or `always`) of a track (0..159) fail, `data` (default: a sector
#            missing) or `sync` (no sync mark); up to 8 entries; for make amiga-faulttest (port/tools/amiga/faulttest.py);
#            the writes of a track: `wprot` (seems write protected), `change` (seems taken out), `wdma` (the DMA never
#            ends), `wbad` (a bad bit written), `wskip` (nothing written, success reported): rawdisk.h RD_F_W*
# Tools: vasm, vlink and vbcc, built from pinned sources into .buildtools/ by port/scripts/amiga_tools.sh (run here when
# missing). Called by `make amiga-build`.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
BENCH=${BENCH:-}
[[ $BENCH == 0 ]] && BENCH=""
LASER=${LASER:-}
[[ $LASER == 0 ]] && LASER=""
[[ -z $LASER || $BENCH ]] || { echo "LASER=1 needs BENCH=1" >&2; exit 1; }
ENEMY=${ENEMY:-}
[[ $ENEMY == 0 ]] && ENEMY=""
[[ -z $ENEMY || $BENCH ]] || { echo "ENEMY=1 needs BENCH=1" >&2; exit 1; }
if [[ $LASER ]]; then export CRACK_TEST_LEVEL=laser; unset CRACK_TEST_BONUS
elif [[ $ENEMY ]]; then export CRACK_TEST_LEVEL=enemy_bench; unset CRACK_TEST_BONUS
elif [[ $BENCH ]]; then export CRACK_TEST_BONUS=${CRACK_TEST_BONUS:-all}; fi
THREEBALL=${THREEBALL:-}
[[ $THREEBALL == 0 ]] && THREEBALL=""
RUBBLE=${RUBBLE:-}
[[ $RUBBLE == 0 ]] && RUBBLE=""
[[ -z $RUBBLE || $BENCH ]] || { echo "RUBBLE=1 needs BENCH=1" >&2; exit 1; }
DEMO=${DEMO:-}
[[ $DEMO == 0 ]] && DEMO=""
[[ -z $DEMO || $BENCH ]] || { echo "DEMO=1 needs BENCH=1" >&2; exit 1; }
AIM=${AIM:-}
[[ $AIM == 0 ]] && AIM=""
[[ -z $AIM || $BENCH ]] || { echo "AIM=1 needs BENCH=1" >&2; exit 1; }
HIDEMO=${HIDEMO:-}
[[ $HIDEMO == 0 ]] && HIDEMO=""
FAULT=${FAULT:-}
[[ -z $FAULT || -z $BENCH$THREEBALL$HIDEMO ]] || { echo "FAULT= is a build of its own (not with BENCH, THREEBALL, HIDEMO)" >&2; exit 1; }
SUFFIX=${BENCH:+_bench}${THREEBALL:+_threeball}${HIDEMO:+_hidemo}${FAULT:+_fault}${RUBBLE:+_rubble}${LASER:+_laser}${DEMO:+_demo}${AIM:+_aim}${ENEMY:+_enemy}   # ADF name and work folder of a test build
port/scripts/amiga_tools.sh >/dev/null
port/scripts/web.sh --assets # build/assets (not in git): made or brought up to date first
VBCC=.buildtools/amiga/vbccm68k
VASM=.buildtools/amiga/vasmm68k_mot
VLINK=.buildtools/amiga/vlink
W=build/work/amiga${SUFFIX//_/-}
mkdir -p "$W" build/amiga
PY=.buildtools/venv/bin/python
[[ -x $PY ]] || PY=python3

asm68() {
    local base
    base=$(basename "$1" .s)
    "$VASM" -quiet -m68000 -Fvobj -o "$W/$base.o" "$1"
}
cc68() {
    local base
    base=$(basename "$1" .c)
    "$VBCC" -quiet -c99 -cpu=68000 -O=1 ${BENCH:+-DBENCH} ${THREEBALL:+-DTHREEBALL} ${HIDEMO:+-DHIDEMO} ${RUBBLE:+-DRUBBLE} ${DEMO:+-DBENCH_DEMO} ${LASER:+-DBENCH_LASER} ${ENEMY:+-DBENCH_ENEMY} ${AIM:+-DBENCH_AIM=$AIM} ${FAULT:+-DRD_FAULT -DRD_FAULT_CFG} -Iport/core -Iport/amiga/game -I"$W" "$1" -o="$W/$base.s"
    asm68 "$W/$base.s"
}

asm68 port/amiga/start.s
asm68 port/amiga/runtime.s
asm68 port/amiga/music_irq.s
asm68 port/amiga/rubble.s
cc68 port/amiga/test/colours.c
# link with a link script from port/amiga/link.ld (code + data + BSS from MEM_CODE; the game: with the regions of
# memmap.h, make_memmap.py); rawbin1 writes the BSS too: cut at the data end
CODE=$(sed -n 's/^#define MEM_CODE \(0x[0-9a-f]*\).*/\1/p' port/amiga/game/memmap.h)
link() {   # link <script> <name> <objects...>: $W/<name>.bin, $W/<name>.map
    local ld=$1 n=$2; shift 2
    "$VLINK" -brawbin1 -T "$ld" -M -o "$W/$n.full" "$@" > "$W/$n.map"
    local dat dend
    dat=$(sed -n 's/^ *\([0-9a-f]*\) \.data  (size \([0-9a-f]*\)[,)].*/\1 \2/p' "$W/$n.map" | head -1)
    [[ $dat ]] || dat=$(sed -n 's/^ *\([0-9a-f]*\) \.text  (size \([0-9a-f]*\)[,)].*/\1 \2/p' "$W/$n.map" | head -1)   # no .data: the code end
    dend=$(( 16#${dat% *} + 16#${dat#* } ))
    head -c $(( dend - CODE )) "$W/$n.full" > "$W/$n.bin"
}
link port/amiga/link.ld colours "$W/start.o" "$W/colours.o"
python3 port/tools/amiga/make_adf.py --program "$W/colours.bin" --out build/amiga/colours.adf

if [[ $FAULT ]]; then   # the fault table (rawdisk.c RD_FAULT_INIT)
    "$PY" - "$FAULT" > "$W/fault.h" <<'PYEOF'
import sys
kinds = {'data': 1, 'sync': 2, 'wprot': 3, 'change': 4, 'wdma': 5, 'wbad': 6, 'wskip': 7}   # rawdisk.h RD_F_*
es = []
for e in sys.argv[1].split(','):
    p = e.split(':')
    t, c, k = int(p[0]), p[1], kinds[p[2] if len(p) > 2 else 'data']
    c = 255 if c == 'always' else int(c)
    assert 0 <= t < 160 and 0 < c <= 255, e
    es.append(f'{{{t}, {c}, {k}}}')
assert 0 < len(es) <= 8, 'FAULT: 1..8 entries'
print(f"/* generated by port/scripts/amiga.sh FAULT={sys.argv[1]} */\n#define RD_FAULT_INIT {', '.join(es)}")
PYEOF
fi
# data blocks first: the C code includes the disk layout they produce (disk.h)
"$PY" port/tools/amiga/make_gamedata.py --out-dir "$W"
cc68 port/core/cg_game.c
cc68 port/core/cg_music.c
# the bench runs the game only: the other screens are left out of its program (with the measuring code it would be too long)
screens=(menu info hiscore intro2)   # v2 2026-12-27: info = the menu's pages (ABOUT, HOW TO PLAY)
[[ $BENCH ]] && screens=()
objs=() cobjs=()
for f in main hw game ${screens[@]+"${screens[@]}"} rawdisk mfm hilist; do
    cc68 "port/amiga/game/$f.c"
    objs+=("$W/$f.o")
done
if [[ ${#screens[@]} -gt 0 ]]; then   # v2: the build version for ABOUT (crack_version, as the desktop's cbuild.sh)
    printf '/* generated by port/scripts/amiga.sh */\nconst char crack_version[] = "%s";\n' "$(port/scripts/version.sh)" >"$W/version.c"
    cc68 "$W/version.c"
    objs+=("$W/version.o")
fi
for f in ${screens[@]+"${screens[@]}"}; do
    cc68 "port/core/cg_$f.c"
    cobjs+=("$W/cg_$f.o")
done
if [[ ${#screens[@]} -gt 0 ]]; then   # code review L20: the data checks of the menu, intro 2 and hall of fame blocks
    cc68 port/core/cg_data.c
    cobjs+=("$W/cg_data.o")
fi
# the regions of memmap.h placed after the BSS (sizes of the blocks just built) -> $W/link.ld
"$PY" port/tools/amiga/make_memmap.py port/amiga/game/memmap.h "$W" port/amiga/link.ld "$W/link.ld"
link "$W/link.ld" crack "$W/start.o" "${objs[@]}" "$W/cg_game.o" "$W/cg_music.o" ${cobjs[@]+"${cobjs[@]}"} "$W/runtime.o" "$W/music_irq.o" "$W/rubble.o"
# every region of every screen against the link and the built sizes (port/amiga/game/memmap.h) -> $W/memmap.txt
"$PY" port/tools/amiga/check_memmap.py port/amiga/game/memmap.h "$W" "$W/crack.map"
blobs=()
while read -r b; do blobs+=(--blob "$b"); done < "$W/disk.txt"
python3 port/tools/amiga/make_adf.py --program "$W/crack.bin" --out "build/amiga/crack$SUFFIX.adf" --version "$(port/scripts/version.sh)" --boot-text "$W/boot_text.bin" "${blobs[@]}"
