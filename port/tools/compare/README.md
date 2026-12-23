# C core vs HTML port: pixel comparison

The desktop, iOS and web apps run the C core (`port/core`). These scripts compare its screens with the HTML pages,
frame by frame: the C side is the headless tool `port/core/test/headless.c` (built by `port/scripts/ctool.sh
headless`; until 2026-12-05 the Rust example `crack-core/examples/headless.rs`, which gave the same pictures).

The scripts read the HTML version from `build/web`: run `make web-build` first.

**Branch `main` only.** The HTML pages are the reference of the faithful version. On `v2` the core departs from them on
purpose (ball model, effects, screens), so a comparison there shows those changes, not bugs. Run it from a `main`
checkout (e.g. `git worktree add ../crack-main main`). Playwright is not in `tools/requirements.txt`: install it into
the venv for a run (`.buildtools/venv/bin/pip install playwright`); the scripts drive the installed Google Chrome
(`channel='chrome'`; `compare_js_dump.py`: `/usr/bin/google-chrome`).

Local (Mac) version for the game, does both sides and the diff: `compare_game.py`

    python3 port/tools/compare/compare_game.py 0:1085:7 --seed 7                              # scripted input
    python3 port/tools/compare/compare_game.py 0:4000:5 --seed 7 --demo                       # demo mode
    python3 port/tools/compare/compare_game.py 0:1000:5 --seed 5 --stage M --level 24
    python3 port/tools/compare/compare_game.py 90:330:1 --seed 7 --next 100                    # cheat X at frame 100: level change
    python3 port/tools/compare/compare_coconut.py 0:1640:2 --seed 7                             # coconut game (--bonus N: bonus count in the main game)
    python3 port/tools/compare/compare_game.py 0:12000:5 --seed 1 --script catch               # bonus test row: follow the ball, catch bonuses
    python3 port/tools/compare/compare_game.py 0:2200:3 --seed 1 --script catch-even           # same, even MousX at the catch (bonus 17 = second paddle)

Result (2026-11-18, real Stage A, no test patch): 0 differing pixels until the game/demo ends (afterwards the headless
example restarts by design). With the enemies (2026-11-26): `0:12000:4 --seed 7 --script catch` (16 enemies, ball and
paddle hits, two level changes) and `0:8000:4 --demo` with seeds 3 and 7: 0 differing pixels until the end. The page's own setInterval loop is switched off before `paused=true`.

The older scripts below were written for the cloud session (paths `/mnt/user-data/...`, `/usr/bin/google-chrome`):

Same seed, same scripted input (pointer moves, launch click), frame by frame; the PNG/RGBA dumps are compared pixel by pixel.
Needs python3, playwright (+ Chrome), pillow, numpy and a built `headless` example.

    F=$(seq -s, 0 5 1000)
    python3 port/tools/compare/compare_js_dump.py $F 11 /tmp/js "&stage=C&level=5"      # edit the web path inside the script
    port/scripts/ctool.sh headless --run --seed 11 --stage C --level 5 --frames $F --out /tmp/c
    python3 port/tools/compare/compare_diff.py $F                                        # prints frames with differing pixels

Result (2026-11-18): stage A L1 (every 7th frame to 1085), stage C L5, F L12, K L20 (every 5th frame to 1000): 0 differing pixels
until the game over; after the black screen the headless run restarts the game by design (the HTML page stays black).

## Intros
`compare_intro.py` does both sides itself (HTML page driven by `tick()` in Chrome, C headless dumps, diff); run from the project root:

    python3 port/tools/compare/compare_intro.py intro1 0:760:2
    python3 port/tools/compare/compare_intro.py intro2 0:10620:20
    python3 port/tools/compare/compare_intro.py intro2 1490:1560:1 --click 1500

Result (2026-11-18, the Rust side then): 0 differing pixels in all runs.

## Menu and hall of fame
`compare_screen.py` replays the same scripted events (mouse, keys, wheel) in the HTML page and the C headless tool:

    python3 port/tools/compare/compare_screen.py menu 0:240:1 --events "5:move:100.5:58.5,15:move:100.5:120.5,20:down:L:100.5:120.5,23:up:L,30:move:100.5:160.5,35:down:L:100.5:160.5,37:up:L,45:move:230.5:70.5,50:down:R:230.5:70.5,90:up:R,100:down:L:230.5:70.5,112:up:L,120:key:ArrowDown,125:key:ArrowUp,130:key:ArrowDown,140:move:100.5:90.5,145:key:Enter,150:down:L:100.5:58.5"
    python3 port/tools/compare/compare_screen.py menu 1490:1580:1
    python3 port/tools/compare/compare_screen.py hiscore 0:470:1 --score 50000 --events "250:key:R,254:key:E,258:key:N,262:key:Backspace,266:key:E,270:key:Space,274:key:1,276:key:/,280:key:Enter,420:key:ArrowDown,425:key:PageDown,430:wheel:100,435:wheel:-40,440:key:h,445:key:End,450:key:Escape"
    python3 port/tools/compare/compare_screen.py hiscore 0:120:1 --events "5:key:PageDown,10:key:PageDown,20:wheel:250,30:key:End,40:key:h,45:key:End,60:key:Home,70:key:ArrowDown,80:key:Escape,90:key:ArrowDown"

Result (2026-11-18): 0 differing pixels in all four runs.
