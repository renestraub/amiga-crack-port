# Handoff (2026-12-13: difficulties + continue after game over merged, #19)

Per-PR detail of v2 (#1–#19): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md` (#18 in full there), and the long form of this file up to #17 in git
(`git show 7ea2b9f:HANDOFF.md`).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** at `4c82985` "v2: continue after game over
  on EASY / NORMAL (item 23) (#19)", pushed; PRs #1–#19 merged (squash). Only branches `main`, `v2` (local and
  remote; `feature/difficulty` deleted); new work on `feature/<name>` from `v2`, PR back (squash).
- All platforms on the one C core; `make build`, `make test` (176 + 35 checks) pass (after #19). This handoff
  (`HANDOFF.md`, `docs/TODO.md`) is uncommitted.
- **#19 difficulties** (`cg_game.c set_difficulty`, `CgOptions.difficulty` from the menu via `cg_flow.c new_game`,
  also for the demo): EASY paddle size 2 (32 px), ball 3.0 px/frame, auto launch 10 s, no enemies; NORMAL size 3
  (30 px), 3.0 px, 5 s, no enemies; HARD size 4 (28 px), 3.4 px (4 sub-steps × `VEL85`), 5 s, enemies. EASY at
  2.55 px was too easy (René). Desktop / headless `--difficulty easy|normal|hard`; hosts must set it (0 = EASY).
- **#19 continue (item 23):** EASY / NORMAL, phase `CG_CONTINUE` after the 0.5 s game over: "CONTINUE 9".."0" +
  "CLICK" (`CG_CONT_*`), click → same level, bricks kept, 3 lives, score 0; timeout / Esc → hall of fame as before.
- `docs/GAMEPLAY_IMPROVEMENTS.md`: Priority / High / Medium / Low / Done; items 1–56, numbers fixed, new items → Low.
- Done on v2 (short): ball shadow bob (#1), power tower fade (#2), `make amiga-bench` (#3), menu 320×200 (#4),
  coconut game removed (#6), game screen polish + v2 artwork (#8), new ball model (#9, `docs/BALL_MODEL.md`), make
  target scheme (#11), menu rework with run-time font (#12), intro 2 black (#13), sticky paddle bend (#14), 5°
  minimum angle (#15), smooth display on host apps (#16), armed magnet pulse + iOS magnet zone / left-handed (#17),
  hall of fame idle scroll + wipes + music hand-over + new sky / water (#18), difficulties + continue (#19).

## Key technical findings (verified, do not re-investigate)
- **Amiga bench** (`make amiga-bench`, 2026-12-11, after #9; drawing unchanged by #19, re-checked 2026-12-13; the
  bench now runs difficulty HARD):

  | drawing, raster lines (limit 112) | median | 95 % | 99 % | max | over 112 |
  |---|---|---|---|---|---|
  | one ball | 41.1 | 43.8 | 59.7 | 63.8 | 0 % |
  | two balls | 58.9 | 70.3 | 87.7 | 127.3 | 0.04 % |

  Frames over 112 = row-clear brick (type 14) redrawing up to 11 bricks with two balls (item 39 or a brick-redraw
  budget). Whole frame on HARD (#19, 4 ball sub-steps): 99 % 283, max 316 of 313 lines (2 of 18,038 two-ball
  frames over; before: 273 / 306) — a cheaper `move_ball` would fix it.
- **Amiga memory:** code + data `$12000..$21FA6` (8.1 KB free below `$24000`); BSS `$78000..$7B590` (2.4 KB free
  below `$7BF00`). Menu: block `$40000..$4DB54`, copper `$4E000`, empty-picture copy `$4E800..$5B000`, opening
  screen `MEM_M_SHOW` `$5B000..$64C40`. Hall of fame: screen `$5EC00`, text page `$6D800`, copper `$76B00` (1300
  words, 335 colour events). Game: 124 KB free at `$4D360..$6C400`. Map: `port/amiga/game/memmap.h`,
  `check_memmap.py`.
- **#18 music hand-over:** song B runs on between menu and hall of fame; on the Amiga an exec VBL server
  (`music_irq.s music_vbl_on`) ticks it while the OS loads; `hw.c` leaves audio DMA / interrupts alone.
- **#17 magnet:** iOS paddle finger never holds the button (old docs were wrong) → "Arm Magnet" zone; Amiga pulse =
  4 copper words per frame in `update_copper` (`magnet_values`), no drawing cost.
- **#19:** the game font is stylised: `C` looks like `<`, `3` like `>` (the font's style, not a bug). Amiga text in
  the game: `game.c draw_text(T, y, byte column)` (CPU, colour 1 + shadow), used by pause and continue. Tests' `opts()`
  must set `difficulty` (memset 0 = EASY; it once ran all tests on EASY).
- **#14:** the original's left-move branch tests `dy` instead of `dx` → moving left always steepened the ball.
- **Dead ends / artefacts:** `vbench` snapshots show row-by-row wipes in ~17-frame jumps (snapshot artefact, not the
  game). `vbench` with `VBENCH_CLICK=400,1800,3300` reaches the menu (START white at 3190) but later snapshots are
  black: it did not show a game (not resolved; check the game in vAmiga by hand). `CRACK_TEST_BONUS` once did not reach the headless tool (set `g.hold` directly). `ctool.sh` may not
  rebuild after `git stash` round trips (touch the source). `port/amiga/test/profile_game.py` no longer links
  (helper name collisions since 2026-12-05).
- **Other watchouts:** sprites (enemy, shot, falling bonus) draw in front of ball bobs; falling bonus has no shadow;
  on the Amiga one ball's shadow can darken the other; bonus 15 (door) has no cue (item 46); `gfx.bin` section 8
  and `lcnt` / `cur_d0` are unused leftovers; desktop: one double-wait present every 5–8 s (item 52).
- **Tools:** `vbench` runs any ADF with snapshots (`VBENCH_CLICK=400,1800 .buildtools/vamiga-*/build/vbench
  Kickstarts/kick13.rom build/amiga/crack.adf 3200 <out> 2400,3190` → menu). vAmiga keeps disk writes in its own
  copy; RetroShell reads `-1` as a flag (write `$-1`); vAmiga core is GPL v3, test tool only.

## Not yet seen / confirmed by René
- **#19 in play:** the three difficulties' feel; the continue prompt on the Amiga (`make amiga-run`, choose NORMAL,
  let the balls drop) — never seen there; Enter as "click" on the desktop prompt.
- #16 on web and iOS; the 5° aim jump (#15); magnet pulse in vAmiga (C, M, hold button); #18 on the Amiga
  (openings, wipes, sky / water; only checked in headless vAmiga) and its music across loads by ear (also
  `FASTDISK=0`); iOS tap-to-close on a device; #17 on the iPhone (`make ios-run DEVICE=1 START="game --magnet"`:
  thumb over the power tower, left-handed pad speed, pause / close over the score panel).

## Exact next step
1. René: commit this handoff ("Docs: handoff after #19") and push it when wanted.
2. René plays #19 (above) and decides the open points in `docs/TODO.md` (Game, "v2 difficulties"): keep the score
   before a continue for the hall of fame? hall of fame per difficulty? demo difficulty? HARD frame overrun.
3. Then the next v2 item (René picks). Open in `docs/TODO.md`: remove the laser bonus (also fixes the 28 px laser
   paddle on EASY: `cg_game.c laser_step`, bonus type in `begin`), side-wall nudge (probably gone with #15), menu
   settings not saved, web sound hint, demo flat-angle steering. Candidates: High 5 (enemies: now HARD only — remove
   or redesign), 7 + 37, 22, **39 (row clear animation; start in `cg_game.c brick_hit` type 14 and Amiga `game.c`
   brick redraw)**, 46. Medium: 1, 3, 6, 9, 11, 32, 38. Low: 19, 20, 24–30, 51–56.
- Any Amiga drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders via `ctool.sh`, vAmiga.
- Later drawing optimisation (when more bobs come): interleaved bitplanes (1 blit per object) + double buffering;
  each bob ≈ 18 lines.
