#!/usr/bin/env bash
# Test of the own disk loader (port/amiga/game/rawdisk.c) in the vAmiga core (make amiga-loadtest): builds the test disk
# build/amiga/loadtest.adf (port/amiga/test/loadtest.c + a pattern over the disk), runs it (vload, real drive speed,
# the emulator's DSKSYNC helpers off) and prints the result per test. Exit code 0 = all passed. The loader is built with
# RD_FAULT: tests 8.. fake read errors (rawdisk.h rd_fault); v2: tests 15.. write tracks (rd_write: faked and real
# errors), then the disk vload exported is checked (make_loadtest_adf.py --check).
#   SPEED=1|2|4|8|-1   drive speed of the emulator (default 1; -1 = turbo)   FRAMES=3000   KICK=<rom> (Kickstart 1.3)
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
KICK=${KICK:-Kickstarts/kick13.rom}
SPEED=${SPEED:-1}
FRAMES=${FRAMES:-3000}
[[ -f $KICK ]] || { echo "error: no Kickstart 1.3 at $KICK (git-ignored; put your kick13.rom there or set KICK=)" >&2; exit 1; }
port/scripts/amiga_tools.sh >/dev/null
VBCC=.buildtools/amiga/vbccm68k
VASM=.buildtools/amiga/vasmm68k_mot
VLINK=.buildtools/amiga/vlink
W=build/work/loadtest
mkdir -p "$W" build/amiga
for f in start runtime; do "$VASM" -quiet -m68000 -Fvobj -o "$W/$f.o" port/amiga/$f.s; done
for f in port/amiga/game/rawdisk.c port/amiga/game/mfm.c port/amiga/test/loadtest.c; do
    b=$(basename "$f" .c)
    "$VBCC" -quiet -c99 -cpu=68000 -O=1 -DRD_FAULT -Iport/core -Iport/amiga/game "$f" -o="$W/$b.s"
    "$VASM" -quiet -m68000 -Fvobj -o "$W/$b.o" "$W/$b.s"
done
"$VLINK" -brawbin1 -T port/amiga/link.ld -M -o "$W/loadtest.full" "$W/start.o" "$W/loadtest.o" "$W/rawdisk.o" "$W/mfm.o" "$W/runtime.o" > "$W/loadtest.map"
dat=$(sed -n 's/^ *\([0-9a-f]*\) \.data  (size \([0-9a-f]*\)[,)].*/\1 \2/p' "$W/loadtest.map" | head -1)
[[ $dat ]] || dat=$(sed -n 's/^ *\([0-9a-f]*\) \.text  (size \([0-9a-f]*\)[,)].*/\1 \2/p' "$W/loadtest.map" | head -1)   # no .data: the code end
head -c $(( 16#${dat% *} + 16#${dat#* } - 0x1000 )) "$W/loadtest.full" > "$W/loadtest.bin"
python3 port/tools/amiga/make_loadtest_adf.py "$W/loadtest.bin" build/amiga/loadtest.adf "$W/pattern.bin" >/dev/null
vload=$(port/scripts/vamiga.sh | tail -1 | sed 's/ .*//; s#/vbench$#/vload#')
rm -f "$W/written.adf"
st=0
VLOAD_EXPORT="$W/written.adf" "$vload" "$KICK" build/amiga/loadtest.adf "$FRAMES" "$SPEED" || st=$?
# v2: the disk as the write tests left it (vload exports it at checkpoint 7)
if [[ -f $W/written.adf ]]; then python3 port/tools/amiga/make_loadtest_adf.py --check build/amiga/loadtest.adf "$W/written.adf" || st=1
else echo "no exported disk (the write tests did not get to checkpoint 7)"; st=1; fi
exit $st
