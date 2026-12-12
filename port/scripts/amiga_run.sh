#!/usr/bin/env bash
# Run the Amiga version in vAmiga (make amiga-run): build the disk (port/scripts/amiga.sh), write a vAmiga workspace
# build/amiga/<disk>.vamiga (A500, OCS, Kickstart 1.3, 512 KB chip RAM, no slow / fast RAM, PAL) and open it in the
# vAmiga app (macOS, /Applications/vAmiga.app, vAmiga 5).
#   KICK=<rom>       Kickstart 1.3 (default Kickstarts/kick13.rom; git-ignored, not in the repository)
#   ADF=<file.adf>   run this disk instead of building one (e.g. ADF=amiga/disk/Crack.adf, the original)
#   TWOBALL=1, BALL3=1, BENCH=1   build and run that test disk (as port/scripts/amiga.sh)
#   FASTDISK=0       real drive timing (default: vAmiga's turbo drive, `paula dc set SPEED $-1`: a disk transfer
#                    takes no time, a screen change loads about 3x as fast; measured 2026-12-12: boot to the menu
#                    with the drive on for 287 frames instead of 821; the loads go through trackdisk.device, which
#                    copes with it. The drive mechanics setting changes nothing: trackdisk times its steps itself)
# A workspace is a folder: config.retrosh (a RetroShell script vAmiga runs when it opens the workspace), rom.bin and
# df0.adf. It is written fresh on every run, so the disk starts as built (vAmiga keeps hall-of-fame writes in its copy
# until then). A running vAmiga is quit first: one instance at a time.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
KICK=${KICK:-Kickstarts/kick13.rom}
APP=/Applications/vAmiga.app
[[ -d $APP ]] || { echo "error: no vAmiga at $APP (https://dirkwhoffmann.github.io/vAmiga/)" >&2; exit 1; }
[[ -f $KICK ]] || { echo "error: no Kickstart 1.3 at $KICK (git-ignored; put your kick13.rom there or set KICK=)" >&2; exit 1; }

if [[ -z ${ADF:-} ]]; then
    port/scripts/amiga.sh
    [[ ${BENCH:-0} == 0 ]] && BENCH=""
    [[ ${TWOBALL:-0} == 0 ]] && TWOBALL=""
    [[ ${BALL3:-0} == 0 ]] && BALL3=""
    ADF=build/amiga/crack${BENCH:+_bench}${TWOBALL:+_twoball}${BALL3:+_ball3}.adf
fi
[[ -f $ADF ]] || { echo "error: no disk $ADF" >&2; exit 1; }

WS=build/amiga/$(basename "$ADF" .adf).vamiga
if pgrep -xq vAmiga; then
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
cat > "$WS/config.retrosh" <<EOF
# Crack: Amiga 500, OCS, Kickstart 1.3, 512 KB chip RAM, PAL (written by port/scripts/amiga_run.sh)
try amiga set VIDEO_FORMAT PAL
try amiga set WARP_BOOT 0
try amiga set WARP_MODE NEVER
try agnus set REVISION OCS
try denise set REVISION OCS
try cpu set REVISION 68000
try cpu set OVERCLOCKING 0
try mem set CHIP_RAM 512
try mem set SLOW_RAM 0
try mem set FAST_RAM 0
try mem load rom rom.bin
try paula dc set SPEED $speed
try df0 set CONNECT true
try df0 insert df0.adf
try df0 unprotect
EOF
echo "vAmiga: $WS ($ADF, $KICK)"
open -a "$APP" "$WS"
