# Handoff (2026-12-23: PRs #21-#26 merged: Amiga drawing tail, demo bench + logic line, three balls, gentle restart
  after the pause, web sound note)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`, PRs #1-#26), `docs/GAMEPLAY_IMPROVEMENTS.md`, the
done log in `TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (the one before
covers #15-#20), `git show 747de73:HANDOFF.md`, `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `f770cbe` (#26), no open PRs. New work:
  `feature/<name>` from `v2`, one PR each, base `v2` (no stacked PRs). `v2` is protected: a commit on local `v2`
  never reaches GitHub (the last handoff sat there unpushed); handoff updates go through a PR too.
- **Merged today (#15-#20: the previous form of this file):**
  - #21 Amiga drawing tail (`game.c`, Amiga only): HUD at most 2 changed digits per frame, none once the drawing is 90
    lines in (`HUD_DIGITS`, `HUD_LATE`); changed bricks in a pending ring, stop after a cell once the beam is 28 lines
    past 245 (`BRICK_LATE`; a `dirty_all` sweep goes on round the field, `sw_i` / `sw_left`); the enemy hole's next
    picture waits past 40 lines (`HOLE_LATE`). Two balls: max 116.7 -> 106 lines, none over 112.
  - #22 bench tooling: `make amiga-bench DEMO=1` (the demo, a new seed each run, `BENCH_DEMO`); every bench prints a
    **logic line** in `summary.txt` (`bench_logic`, 8 longs at `$3E0`: logic per frame, frames over 313 = lost).
  - #23 three balls (items 11 / 32): bonus 16 = +2 balls, 17 = +1 (was the second paddle, removed), up to three;
    other catches keep the balls; a lost ball is gone, the last one costs a life; several balls fly at 90 / 80 / 70 %
    (`add_balls`, `sbase` / `xb[].base` = floor of the ball's `slow`), the last one back to 100 %; symbols 16 / 17 =
    three / two round 4 x 4 balls; cheat key O = three balls. Core: balls 2..3 in `xb[]` (`xballs`), moved by swapping
    into ball 1; `move_ball` tests bricks only inside the box around the remaining bricks (`brick_box`, `bb_*`; code
    writing `z` directly sets `bb_state = 0`), `bricks_left` from its top row, `check_pad` only at the paddle line.
    Amiga: three ball bobs, BALL3 dummy gone; bench / `TWOBALL=1` play with three real balls (`force_balls`).
    Also: the brown bricks' shine runs as a **wave** (one more per frame, at most 8 at a time: `fl` 160 + d; the
    `FlashAll` phase no longer clears after 8 frames); test option **`CRACK_TEST_LEVEL=n`** (Stage A level n as
    level 1). Profiler: `profile_game.py --balls --hard`.
  - #24 gentle restart after the pause box (item 68): the game stands still 25 frames (only the paddle moves), then
    the balls go from 25 % to full speed in 25 frames (`resume_t`, `wake_n`, `wake` = floor of every ball's `slow`).
  - #25 handoff; #26 web app sound note (`port/web/app/index.html` only): "Click, tap or press a key for sound" bold
    22 px in a box at the bottom (`#msg.note`, `note()`); error "No sound in this browser (...)" clears after 5 s
    (frees the lock hint). René tested it in the browser.
- **Last checks** (2026-12-23, on #26 before the push): `make clean && make build && make test && make check-assets &&
  make converted` pass, `converted/` clean. No Amiga bench run (no Amiga change since #24).

## Key technical findings (verified, do not re-investigate)
- **Amiga logic time** is the limit with three balls, not the drawing: the logic runs during the picture (6-plane DMA
  slows the CPU). Bench HARD, three balls ~75 % of the frames: drawing 99 % 103 lines; logic avg 119 lines, **0.8 %**
  of the frames over 313 (two balls before: 0.4 %). Left: frames with several brick hits at once (`brick_hit` incl.
  the row clear / rubble setup, ~5,500 cycles): `TODO.md` follow-up. 68000 profile three balls HARD: 69,100 cycles
  per frame (88,200 first version).
- **Timing colours cannot measure the logic** (it often ends in the vertical blank: the demo showed a flat 67 lines);
  use the logic line. A whole frame over 313 wraps the line count: `bench_logic` adds 313 when it is below the drawing.
- **Demo logic** (`make amiga-bench DEMO=1`): 0.03 % frames over 313; `demo_land` is computed, not stepped (since #12),
  `demo_land` + `demo_bonus` ~9 lines avg. Nothing to do.
- **vbcc:** a 176-cell loop with an index costs ~7,000 cycles; rows of 11 cells OR-ed, pointers down columns instead.
- **Shine / brick drawing:** more than 24 changed cells per frame become a `dirty_all` sweep; with `BRICK_LATE` only a
  few cells per frame get drawn, so anything changing many cells per frame must be spread in the core (the wave).
- **Levels with bricks in rows 13..15** (the pause box covers them): Stage A 7, 12, 13, 16, 18, 19, 22 ...; brown-brick
  counts: A 15 33, A 22 43, A 30 39, C 14 82.
- **Pre-PR checks** include `make converted` + `git status converted/` clean. The macOS CI job runs only for tags,
  workflow / tool-script changes and by hand; "not acquired by Runner" is not a test failure.
- **original.sha256** includes v2 assets (menu, bonus symbols `gfx.bin` / `bonus_coin.json` / `bricks.json`):
  changes need `port/scripts/check_assets.sh --update-original`.
- **`make amiga-bench BASE=v2`** uses the local `v2`: fetch / fast-forward it first, or use `BASE=origin/v2`.
- **Amiga text** (`draw_text`) is byte-aligned; > ~15 characters in one frame overrun the budget (see `box_update`).
- **Game palette:** only colour 1 ($FFF) is the same in every level.
- **vplay recipes:** menu at ~2100 with clicks 400,700,1000,1900; a click at 2300 starts the game; keys
  `f:key:<raw dec>` (Esc 69, Space 64, Return 68, P 25, D 34). **Headless:** `--pause F`, `--level N`,
  `--screen menu --events "30:move:x:y"`.
- **TODO.md rule:** a finished item moves to the top of "## Done (log)" (not just ticked).
- Older findings (loading times, emulator tests, blitter clipping, vbcc rules, audio channels): `git show 0d29925:HANDOFF.md`.

## Not yet seen / confirmed by René
- Confirmed today on the Amiga: continue-prompt box, intro 2 skip, pause box over low bricks (A 7), shine wave (A 15),
  three balls with slower extra balls (played with 85 / 70 %; the final 90 / 80 / 70 % not yet played).
- Not yet: #24 gentle restart played by hand; iOS menu button taps and on-screen Esc / pause buttons; #20 name entry
  typed in an app; Linux arm64 slowness; OS-free boot on a real Amiga.

## Exact next step
1. Ask René which item is next. Open candidates (`TODO.md`, Game): the menu font (slant looks bad: previews first),
   keyboard play (cursor / WASD paddle with acceleration), laser items, remember menu settings, the `brick_hit` /
   row-clear logic cost on HARD, item 22 power tower warning (proposal in `TODO.md`); Amiga hall of fame save (raw MFM
   writer, `rawdisk.c`).
2. `git switch -c feature/<name> origin/v2`; show a proposal (preview picture for visual work) first, code after OK.
3. Before a PR: `make clean && make build && make test && make check-assets && make converted` (`converted/` clean);
   Amiga drawing changes: `make amiga-bench BASE=origin/v2`; logic changes: the logic line in `summary.txt`.
