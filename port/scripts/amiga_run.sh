#!/usr/bin/env bash
# Run the Amiga version in vAmiga (make amiga-run): build the disk (port/scripts/amiga.sh), write a vAmiga workspace
# build/amiga/<disk>.vamiga (A500, OCS, Kickstart 1.3, 512 KB chip RAM, no slow / fast RAM, PAL) and open it in the
# vAmiga app (macOS, /Applications/vAmiga.app, vAmiga 5).
#   MODEL=A1200      an Amiga 1200 instead (68EC020 14 MHz, AGA, 2 MB chip RAM, Kickstart 3.1) -> <disk>_a1200.vamiga;
#                    vAmiga emulates AGA only partially: FS-UAE or a real A1200 for the last word
#   KICK=<rom>       Kickstart (default Kickstarts/kick13.rom, A1200: Kickstarts/kick31.ROM; git-ignored, not in the repository)
#   ADF=<file.adf>   run this disk instead of building one (e.g. ADF=amiga/disk/Crack.adf, the original)
#   TWOBALL=1, BALL3=1, BENCH=1   build and run that test disk (as port/scripts/amiga.sh)
#   FASTDISK=0       real drive timing, `paula dc set SPEED 1` (default: vAmiga's turbo drive, `paula dc set SPEED $-1`:
#                    a disk transfer takes no time). Use it to judge load times: since 2026-12-19 every load goes
#                    through the own loader (port/amiga/game/rawdisk.c, disk DMA, no trackdisk.device), which times
#                    spin-up, steps and settle itself; the turbo drive only shortens the DMA, so turbo load times say
#                    nothing about a real drive. (Measured 2026-12-12, still with trackdisk.device: boot to the menu
#                    with the drive on for 287 frames in turbo instead of 821.) The load times in docs/C_CORE.md are
#                    measured at real speed (vplay, DC_SPEED 1)
#   MOUSEVEL=<n>     vAmiga's mouse velocity in % (default 66, vAmiga's own 100): vAmiga adds the host's movement (after
#                    macOS's acceleration) to the 8-bit mouse counter at once; a fast sweep over 127 counts in a frame
#                    wraps and the paddle jumps the wrong way. 66 (René 2026-12-21) also makes slow moves finer
# A workspace is a folder: config.retrosh (a RetroShell script vAmiga runs when it opens the workspace), rom.bin and
# df0.adf. It is written fresh on every run, so the disk starts as built (vAmiga keeps hall-of-fame writes in its copy
# until then). A running vAmiga is quit first: one instance at a time.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
MODEL=${MODEL:-A500}
case $MODEL in
    A500) KICK=${KICK:-Kickstarts/kick13.rom} ;;
    A1200) KICK=${KICK:-Kickstarts/kick31.ROM} ;;
    *) echo "error: MODEL=$MODEL: A500 or A1200" >&2; exit 1 ;;
esac
APP=/Applications/vAmiga.app
[[ -d $APP ]] || { echo "error: no vAmiga at $APP (https://dirkwhoffmann.github.io/vAmiga/)" >&2; exit 1; }
[[ -f $KICK ]] || { echo "error: no Kickstart at $KICK (git-ignored; put your ROM there or set KICK=)" >&2; exit 1; }

if [[ -z ${ADF:-} ]]; then
    port/scripts/amiga.sh
    [[ ${BENCH:-0} == 0 ]] && BENCH=""
    [[ ${TWOBALL:-0} == 0 ]] && TWOBALL=""
    [[ ${BALL3:-0} == 0 ]] && BALL3=""
    ADF=build/amiga/crack${BENCH:+_bench}${TWOBALL:+_twoball}${BALL3:+_ball3}.adf
fi
[[ -f $ADF ]] || { echo "error: no disk $ADF" >&2; exit 1; }

WS=build/amiga/$(basename "$ADF" .adf)
[[ $MODEL == A500 ]] || WS+=_a1200
WS+=.vamiga
if [[ ${NOSTART:-0} == 0 ]] && pgrep -xq vAmiga; then
    echo "quitting the running vAmiga"
    osascript -e 'quit app "vAmiga"' || true
    for _ in $(seq 50); do pgrep -xq vAmiga || break; sleep 0.1; done
    pgrep -xq vAmiga && { echo "error: vAmiga is still running (a dialog open?); quit it and run again" >&2; exit 1; }
fi
rm -rf "$WS"
mkdir -p "$WS"
cp "$KICK" "$WS/rom.bin"
cp "$ADF" "$WS/df0.adf"
# RetroShell takes every word starting with "-" as a flag, so -1 (turbo) is written as hex: $-1
[[ ${FASTDISK:-1} == 0 ]] && speed=1 || speed='$-1'
if [[ $MODEL == A1200 ]]; then
    about="Amiga 1200, AGA, 68EC020 at 14 MHz, 2 MB chip RAM, PAL"
    agnus=AGA denise=AGA cpu=68EC020 clock=2 chip=2048 board=A1200
else
    about="Amiga 500, OCS, 512 KB chip RAM, PAL"
    agnus=OCS denise=OCS cpu=68000 clock=0 chip=512 board=A500
fi
cat > "$WS/config.retrosh" <<EOF
# Crack: $about, $(basename "$KICK") (written by port/scripts/amiga_run.sh)
try amiga set VIDEO_FORMAT PAL
try amiga set WARP_BOOT 0
try amiga set WARP_MODE NEVER
try motherboard set MODEL $board
try agnus set REVISION $agnus
try denise set REVISION $denise
try cpu set REVISION $cpu
try cpu set OVERCLOCKING $clock
try mem set CHIP_RAM $chip
try mem set SLOW_RAM 0
try mem set FAST_RAM 0
try mem load rom rom.bin
try paula dc set SPEED $speed
try mouse1 set VELOCITY ${MOUSEVEL:-66}
try df0 set CONNECT true
try df0 insert df0.adf
try df0 unprotect
EOF
echo "vAmiga: $WS ($MODEL, $ADF, $KICK)"
[[ ${NOSTART:-0} == 0 ]] || exit 0   # NOSTART=1: only write the workspace
open -a "$APP" "$WS"
