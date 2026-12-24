# Handoff (2026-12-23: PRs #21-#26 merged: Amiga drawing tail, demo bench + logic line, three balls, gentle restart
  after the pause, web sound note; #27 merged: frozen score after a continue, demo NORMAL, faster HUD place)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`, PRs #1-#26), `docs/GAMEPLAY_IMPROVEMENTS.md`, the
done log in `TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (the one before
covers #15-#20), `git show 747de73:HANDOFF.md`, `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `2ba9d6c` (#27). New work:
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
- **Merged: #27** (`feature/hiscore-place-fast`, decisions of René 2026-12-23 on the difficulties + continue item):
  - a continue keeps the score and freezes it (`g->frozen`, all score increases through `add_score`): the hall of
    fame gets the same score whether the player continues or not; no score-threshold lives after a continue. The HUD
    draws score, place and points (they follow the score) in **colour 7** ($777 in every level, no copper event), not
    by the copper: colour 31 on those lines is also the coins' ring, the laser shot and the aim dots. Amiga:
    `font_digits(..., grey)` = planes 0..2 only, the three fields redrawn once (`hud_grey`).
  - the demo always runs on NORMAL (`cg_init`); one hall of fame for all difficulties; Enter continues on the desktop
    (René checked).
  - `update_score`: a rising score steps the place up from the last one (`position_up`) instead of searching 100
    entries from place 1 (~4,200 cycles per brick hit on the Amiga). Bench `FRAMES=3000` HARD three balls: lost
    frames 17 -> 14.
  - Tests `hiscore_place_steps_up`, `continue_after_game_over` (frozen score / place / points), demo NORMAL. René played
    the grey HUD after a continue: ok. The docs of #27 came after its merge: own PR (`feature/docs-after-27`).
- **Last checks** (2026-12-23, on #27 before the push): `make clean && make build && make test && make check-assets &&
  make converted` pass (79,393 + 39 checks), `converted/` clean; `make amiga-bench BASE=HEAD FRAMES=3000` above.

- **Menu font (#30, merged 2026-12-24):** upright hand-drawn font, the shadow drawn by the code
  (`cg_menu_font_shadow`), even kerning, upright buttons, labels x 69. Checked on desktop and Amiga.
- **PR open: `feature/laser`** (from `origin/v2`, `origin/v2` with #30 merged in; René's decisions 2026-12-23 / 24):
  improved laser bonus. Paddle keeps its width on every difficulty (size 5 / gun pixel no longer used); the ends in
  orange (magnet paddle picture, colours 9..12, new event kinds 5 / 6 in `gfx.bin`, `magnet.json` `laser` / `flash`)
  with a yellow-white muzzle flash per shot (`cg_laser_flash`); held button: a shot every 10 frames, up to 3 in flight
  (`CgShot shot[CG_SHOTS]`, `shot_n`, `shot_t`), +2 power each; multi-ball keeps the laser (`keep_laser`). Amiga:
  sprite 6 as a list down the screen (`shot_list`). Tests: `laser_fires_several_shots`, test key F, headless
  `--laser F`, `CRACK_TEST_LEVEL=laser` (named test levels, `tools/assets/test_levels/`), `make amiga-bench LASER=1`,
  `profile_game.py --laser --stage`. `flash_step` and `laser_step` with pointers (the laser's logic cost 4.2k -> 1.1k
  cycles per frame). Laser bench: drawing as without the laser, 1.6 % of the frames over 313 (normal bench 0.9 %,
  brick redraws of the extra hits: the open HARD frame-time item). `original.sha256` updated (gfx.bin, magnet.json).
  Played by René 2026-12-24, then: the shots hit the top row too (dropped above v 50, not 54); the laser overheats
  instead of blowing up the paddle (no shot past power 230, `CG_LASER_HOT`); from power 180 (`CG_LASER_WARM`, the
  tower's 7th lowest box) every second shot adds power and the gap grows 10 .. 28 frames; at 230 the laser ends as an
  enlargement's time (boom, tower empty, power back to the catch's, `las_p0`); bolts 4 x 5 (were 3 x 4); the shots
  keep the cycling colour 31 (René: no solid colour, it would need 29 / 30 of the pictures or stop the HUD cycling).
  Pitfall found: `cbuild_obj` compares mtimes by the second: a source edited within the second of its compile keeps
  the stale object (`touch` the file a second later).

## Key technical findings (verified, do not re-investigate)
- **Amiga logic time** is the limit with three balls, not the drawing: the logic runs during the picture (6-plane DMA
  slows the CPU). Bench HARD, three balls ~75 % of the frames: drawing 99 % 103 lines; logic avg 119 lines, **0.8 %**
  of the frames over 313 (two balls before: 0.4 %). Left: frames with several brick hits at once (`brick_hit` incl.
  the row clear / rubble setup, ~5,500 cycles): `TODO.md` follow-up. 68000 profile three balls HARD: 69,100 cycles
  per frame (88,200 first version). 2026-12-23 with #27 (`FRAMES=3000`): 14 of ~2,200 frames lost, a burst at
  frames 820..850 (whole frame up to 352 / 386 lines); in frames over 100k cycles (`profile_game.py --balls --hard
  --slow 100000`): `draw_cell` 10.5k, `clear6` 9.9k, `ball_copy` 8.6k, `restore` 8.4k, `move_ball` 7.9k.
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
- Not yet: the laser on the Amiga and on iOS (a tap fires one shot, a held finger fires on; desktop played); #24 gentle restart played by hand; iOS menu button taps and on-screen Esc / pause buttons; #20 name entry
  typed in an app; Linux arm64 slowness; OS-free boot on a real Amiga.

## Exact next step
0. The laser PR (`feature/laser`): René merges it after CI.
1. Ask René which item is next. Open candidates (`TODO.md`, Game): a clearer SCORE / POINTS HUD (idea to be defined),
   keyboard play (cursor / WASD paddle with acceleration), remember menu settings, the `brick_hit` /
   row-clear logic cost on HARD, item 22 power tower warning (proposal in `TODO.md`); Amiga hall of fame save (raw MFM
   writer, `rawdisk.c`).
2. `git switch -c feature/<name> origin/v2`; show a proposal (preview picture for visual work) first, code after OK.
3. Before a PR: `make clean && make build && make test && make check-assets && make converted` (`converted/` clean);
   Amiga drawing changes: `make amiga-bench BASE=origin/v2`; logic changes: the logic line in `summary.txt`.
