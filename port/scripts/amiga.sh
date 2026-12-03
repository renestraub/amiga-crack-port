#!/usr/bin/env bash
# New Amiga version (prototype, branch c-core): compile with vbcc + vasm + vlink into raw binaries for $12000 and put
# them on bootable ADFs (port/tools/amiga/make_adf.py).
#   build/amiga/colours.adf   boot test (colour bars)
#   build/amiga/crack.adf     the game with the C core: menu, game, demo, hall of fame (port/amiga/game, data blocks
#                             from make_gamedata.py)
# Tools: built from source in .tools/src (vasm, vlink, vbcc), see docs/C_CORE.md.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
T=.tools/src
VBCC=$T/vbcc/bin/vbccm68k
VASM=$T/vasm/vasmm68k_mot
VLINK=$T/vlink/vlink
for x in "$VBCC" "$VASM" "$VLINK"; do
    [[ -x $x ]] || { echo "missing $x (see docs/C_CORE.md, tools)" >&2; exit 1; }
done
W=build/work/amiga
mkdir -p "$W" build/amiga
PY=.tools/venv/bin/python
[[ -x $PY ]] || PY=python3

asm68() {
    local base
    base=$(basename "$1" .s)
    "$VASM" -quiet -m68000 -Fvobj -o "$W/$base.o" "$1"
}
cc68() {
    local base
    base=$(basename "$1" .c)
    "$VBCC" -quiet -c99 -cpu=68000 -O=1 -Iport/core -Iport/amiga/game "$1" -o="$W/$base.s"
    asm68 "$W/$base.s"
}

asm68 port/amiga/start.s
asm68 port/amiga/runtime.s
cc68 port/amiga/test/colours.c
"$VLINK" -brawbin1 -Ttext 0x12000 -o "$W/colours.bin" "$W/start.o" "$W/colours.o"
python3 port/tools/amiga/make_adf.py --program "$W/colours.bin" --out build/amiga/colours.adf

cc68 port/core/cg_game.c
objs=()
for f in main hw game menu hiscore; do
    cc68 "port/amiga/game/$f.c"
    objs+=("$W/$f.o")
done
"$VLINK" -brawbin1 -Ttext 0x12000 -M -o "$W/crack.bin" "$W/start.o" "${objs[@]}" "$W/cg_game.o" "$W/runtime.o" > "$W/crack.map"
bss=$(sed -n 's/^ *\([0-9a-f]*\) \.bss  (size \([0-9a-f]*\),.*/\1 \2/p' "$W/crack.map" | head -1)
end=""
[[ -n $bss ]] && end=$(printf '%x' $(( 16#${bss% *} + 16#${bss#* } )))
if [[ -z $end ]] || (( 16#$end > 16#1e000 )); then
    echo "program + BSS end at \$${end:-?}, beyond \$1E000 (screen)" >&2
    exit 1
fi
echo "program + BSS: \$12000 .. \$$end"
# data blocks; disk offsets and memory: port/amiga/game/hw.h (the hall of fame block must end below its screen at $49000)
"$PY" port/tools/amiga/make_gamedata.py --out-dir "$W"
hs=$(wc -c < "$W/hisc.bin"); ms=$(wc -c < "$W/menu.bin"); gs=$(wc -c < "$W/game.bin")
(( 0x2a000 + hs <= 0x49000 )) || { echo "hisc.bin too large ($hs bytes)" >&2; exit 1; }
(( 0x2a000 + gs <= 0x7c000 && gs <= 0x60000 )) || { echo "game.bin too large ($gs bytes)" >&2; exit 1; }
(( ms <= 0x10000 )) || { echo "menu.bin too large ($ms bytes)" >&2; exit 1; }
python3 port/tools/amiga/make_adf.py --program "$W/crack.bin" --out build/amiga/crack.adf \
    --blob "$W/hilist.bin@0xf000" --blob "$W/game.bin@0x10000" --blob "$W/menu.bin@0x70000" --blob "$W/hisc.bin@0x80000"
