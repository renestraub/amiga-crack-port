#!/usr/bin/env bash
# New Amiga version (prototype, branch c-core): compile port/amiga with vbcc + vasm + vlink into a raw binary
# for $12000 and put it on a bootable ADF (port/tools/amiga/make_adf.py).
#   port/scripts/amiga.sh            build build/amiga/colours.adf (boot test: colour bars)
# Tools: built from source in .tools/src (vasm, vlink, vbcc), see docs/BUILD.md.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
T=.tools/src
VBCC=$T/vbcc/bin/vbccm68k VASM=$T/vasm/vasmm68k_mot VLINK=$T/vlink/vlink
for x in "$VBCC" "$VASM" "$VLINK"; do [[ -x $x ]] || { echo "missing $x (see docs/BUILD.md, Amiga tools)" >&2; exit 1; }; done
W=build/work/amiga
mkdir -p "$W" build/amiga

cc68() { "$VBCC" -quiet -c99 -cpu=68000 -O=1 "$1" -o="$W/$(basename "${1%.c}").s"; asm68 "$W/$(basename "${1%.c}").s"; }
asm68() { "$VASM" -quiet -m68000 -Fvobj -o "$W/$(basename "${1%.s}").o" "$1"; }

asm68 port/amiga/start.s
cc68 port/amiga/test/colours.c
"$VLINK" -brawbin1 -Ttext 0x12000 -o "$W/colours.bin" "$W/start.o" "$W/colours.o"
python3 port/tools/amiga/make_adf.py --program "$W/colours.bin" --out build/amiga/colours.adf
