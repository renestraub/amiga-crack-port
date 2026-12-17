#!/usr/bin/env bash
# New Amiga version (prototype, branch c-core): compile with vbcc + vasm + vlink into raw binaries for $11000 and put
# them on bootable ADFs (port/tools/amiga/make_adf.py).
#   build/amiga/colours.adf   boot test (colour bars)
#   build/amiga/crack.adf     the game with the C core: menu, game, demo, hall of fame (port/amiga/game, data blocks
#                             from make_gamedata.py)
#   BENCH=1: build/amiga/crack_bench.adf instead, the test bench for the frame time (make amiga-bench): straight into
#            the game, the paddle steered by the program, the bonus test row (CRACK_TEST_BONUS, default all), cheat
#            mode (no game over), time measurement on (main.c / game.c, BENCH)
#   TWOBALL=1: build/amiga/crack_twoball.adf instead, the normal game (mouse) with a second ball whenever one ball
#            flies (the two-ball bonus as a constant test load; game.c, TWOBALL)
#   HIDEMO=1: build/amiga/crack_hidemo.adf instead, straight into the hall of fame's name entry for place 99 (Herby walks
#            in, the name is typed, he jumps away), again and again (main.c, HIDEMO; for pictures with vplay)
#   BALL3=1: with BENCH=1 or TWOBALL=1, a dummy third ball drawn whenever two are (drawing load only, it hits
#            nothing; game.c, BALL3): build/amiga/crack_bench_ball3.adf / crack_twoball_ball3.adf
# Tools: vasm, vlink and vbcc, built from pinned sources into .buildtools/ by port/scripts/amiga_tools.sh (run here when
# missing). Called by `make amiga-build`.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
BENCH=${BENCH:-}
[[ $BENCH == 0 ]] && BENCH=""
if [[ $BENCH ]]; then export CRACK_TEST_BONUS=${CRACK_TEST_BONUS:-all}; fi
TWOBALL=${TWOBALL:-}
[[ $TWOBALL == 0 ]] && TWOBALL=""
BALL3=${BALL3:-}
[[ $BALL3 == 0 ]] && BALL3=""
HIDEMO=${HIDEMO:-}
[[ $HIDEMO == 0 ]] && HIDEMO=""
[[ -z $BALL3 || $BENCH || $TWOBALL ]] || { echo "BALL3=1 needs BENCH=1 or TWOBALL=1" >&2; exit 1; }
SUFFIX=${BENCH:+_bench}${TWOBALL:+_twoball}${HIDEMO:+_hidemo}${BALL3:+_ball3}   # ADF name and work folder of a test build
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
    "$VBCC" -quiet -c99 -cpu=68000 -O=1 ${BENCH:+-DBENCH} ${TWOBALL:+-DTWOBALL} ${HIDEMO:+-DHIDEMO} ${BALL3:+-DBALL3} -Iport/core -Iport/amiga/game -I"$W" "$1" -o="$W/$base.s"
    asm68 "$W/$base.s"
}

asm68 port/amiga/start.s
asm68 port/amiga/runtime.s
asm68 port/amiga/music_irq.s
cc68 port/amiga/test/colours.c
# link with port/amiga/link.ld (code + data at $11000, BSS at $78000); rawbin1 pads up to the BSS: cut at the data end
link() {   # link <name> <objects...>: $W/<name>.bin, $W/<name>.map; sets dend / bend (ends of data and BSS)
    local n=$1; shift
    "$VLINK" -brawbin1 -T port/amiga/link.ld -M -o "$W/$n.full" "$@" > "$W/$n.map"
    local dat bss
    dat=$(sed -n 's/^ *\([0-9a-f]*\) \.data  (size \([0-9a-f]*\),.*/\1 \2/p' "$W/$n.map" | head -1)
    bss=$(sed -n 's/^ *\([0-9a-f]*\) \.bss  (size \([0-9a-f]*\),.*/\1 \2/p' "$W/$n.map" | head -1)
    dend=$(( 16#${dat% *} + 16#${dat#* } )); bend=$(( 16#${bss% *} + 16#${bss#* } ))
    head -c $(( dend - 0x11000 )) "$W/$n.full" > "$W/$n.bin"
}
link colours "$W/start.o" "$W/colours.o"
python3 port/tools/amiga/make_adf.py --program "$W/colours.bin" --out build/amiga/colours.adf

# data blocks first: the C code includes the disk layout they produce (disk.h)
"$PY" port/tools/amiga/make_gamedata.py --out-dir "$W"
cc68 port/core/cg_game.c
cc68 port/core/cg_music.c
cc68 port/core/cg_menu.c
cc68 port/core/cg_intro1.c
cc68 port/core/cg_intro2.c
cc68 port/core/cg_hiscore.c
objs=()
for f in main hw game menu hiscore intro1 intro2 rawdisk; do
    cc68 "port/amiga/game/$f.c"
    objs+=("$W/$f.o")
done
link crack "$W/start.o" "${objs[@]}" "$W/cg_game.o" "$W/cg_music.o" "$W/cg_menu.o" "$W/cg_intro1.o" "$W/cg_intro2.o" "$W/cg_hiscore.o" "$W/runtime.o" "$W/music_irq.o"
printf 'code + data: $11000 .. $%X (limit $24000), BSS: $78000 .. $%X (limit $7BF00)\n' $dend $bend
# every region of every screen against the built sizes (port/amiga/game/memmap.h) -> $W/memmap.txt
"$PY" port/tools/amiga/check_memmap.py port/amiga/game/memmap.h "$W" $dend $bend
blobs=()
while read -r b; do blobs+=(--blob "$b"); done < "$W/disk.txt"
python3 port/tools/amiga/make_adf.py --program "$W/crack.bin" --out "build/amiga/crack$SUFFIX.adf" --version "$(port/scripts/version.sh)" "${blobs[@]}"
