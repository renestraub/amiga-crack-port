#!/usr/bin/env bash
# New Amiga version (prototype, branch c-core): compile with vbcc + vasm + vlink into raw binaries for $12000 and put
# them on bootable ADFs (port/tools/amiga/make_adf.py).
#   build/amiga/colours.adf   boot test (colour bars)
#   build/amiga/crack.adf     the game with the C core: menu, game, demo, hall of fame (port/amiga/game, data blocks
#                             from make_gamedata.py)
# Tools: vasm, vlink and vbcc, built from pinned sources into .buildtools/ by port/scripts/amiga_tools.sh (run here when
# missing). Called by `make amiga`.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
port/scripts/amiga_tools.sh >/dev/null
port/scripts/web.sh --assets # build/assets (not in git): made or brought up to date first
VBCC=.buildtools/amiga/vbccm68k
VASM=.buildtools/amiga/vasmm68k_mot
VLINK=.buildtools/amiga/vlink
W=build/work/amiga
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
    "$VBCC" -quiet -c99 -cpu=68000 -O=1 -Iport/core -Iport/amiga/game -I"$W" "$1" -o="$W/$base.s"
    asm68 "$W/$base.s"
}

asm68 port/amiga/start.s
asm68 port/amiga/runtime.s
asm68 port/amiga/music_irq.s
cc68 port/amiga/test/colours.c
# link with port/amiga/link.ld (code + data at $12000, BSS at $78000); rawbin1 pads up to the BSS: cut at the data end
link() {   # link <name> <objects...>: $W/<name>.bin, $W/<name>.map; sets dend / bend (ends of data and BSS)
    local n=$1; shift
    "$VLINK" -brawbin1 -T port/amiga/link.ld -M -o "$W/$n.full" "$@" > "$W/$n.map"
    local dat bss
    dat=$(sed -n 's/^ *\([0-9a-f]*\) \.data  (size \([0-9a-f]*\),.*/\1 \2/p' "$W/$n.map" | head -1)
    bss=$(sed -n 's/^ *\([0-9a-f]*\) \.bss  (size \([0-9a-f]*\),.*/\1 \2/p' "$W/$n.map" | head -1)
    dend=$(( 16#${dat% *} + 16#${dat#* } )); bend=$(( 16#${bss% *} + 16#${bss#* } ))
    head -c $(( dend - 0x12000 )) "$W/$n.full" > "$W/$n.bin"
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
cc68 port/core/cg_coconut.c
objs=()
for f in main hw game menu hiscore intro1 intro2 coconut; do
    cc68 "port/amiga/game/$f.c"
    objs+=("$W/$f.o")
done
link crack "$W/start.o" "${objs[@]}" "$W/cg_game.o" "$W/cg_music.o" "$W/cg_menu.o" "$W/cg_intro1.o" "$W/cg_intro2.o" "$W/cg_hiscore.o" "$W/cg_coconut.o" "$W/runtime.o" "$W/music_irq.o"
printf 'code + data: $12000 .. $%X (limit $24000), BSS: $78000 .. $%X (limit $7BF00)\n' $dend $bend
(( dend <= 0x24000 )) || { echo "code + data reach the screens' memory at \$24000" >&2; exit 1; }
(( bend <= 0x7bf00 )) || { echo "BSS beyond \$7BF00 (time measurement of the intros)" >&2; exit 1; }
# the blocks must fit their memory (addresses: hw.h and the screen files)
fits() { (( $1 + $(wc -c < "$W/$2") <= $3 )) || { echo "$2 does not fit below \$$(printf %X $3)" >&2; exit 1; }; }
fits 0x30000 game.bin 0x6c400   # STAGEBUF (game.c)
fits 0x40000 menu.bin 0x4d000   # above the music player
fits 0x3fc00 hisc.bin 0x5e400   # above the music player
fits 0x2a000 intro1.bin 0x53000
fits 0x3fc80 intro2.bin 0x5e800
fits 0x3ea00 ccn.bin 0x78000   # the game loads its block and stage again afterwards
blobs=()
while read -r b; do blobs+=(--blob "$b"); done < "$W/disk.txt"
python3 port/tools/amiga/make_adf.py --program "$W/crack.bin" --out build/amiga/crack.adf --version "$(port/scripts/version.sh)" "${blobs[@]}"
