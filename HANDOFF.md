# Handoff (2026-12-15: timed-bonus warning merged, #29)

Per-PR detail of v2 (#1–#29): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md`; earlier long forms of this file in git (`git show 7ea2b9f:HANDOFF.md`, up to #17).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** at `be74ee4` (#29), local = remote; PRs
  #1–#29 merged (squash). New work on `feature/<name>` from `v2`, PR back. The merged `feature/*` branches
  (music-fade, no-reverse-paddle, bonus-large-paddle, life-bonus-keeps-others, door-gate, bonus-after-life-lost, time-warning) can
  be deleted when René says so. This update of `HANDOFF.md` is not committed.
- **#29 (`feature/time-warning`):** the last 8 s of a timed bonus (item 60 / 46): grandfather-clock
  tick-tock (new sample `art/clock_tick.wav`, `tools/assets/synth_clock.py`, `CG_SND_CLOCK`, 9th effect slot on all
  platforms), pause 0.5 s → 0.18 s, pitch +⅓, boom when the time is up, the lit tower boxes blink, other effects
  ducked (`duck_gain`; Amiga per-channel volume from `gain`, 128 ignored). Test option `TIMER=<s>` (`make
  desktop-run`, `--timer`, `CgOptions.bonus_s`, desktop only). `make test`, `check-assets` (original.sha256
  updated), Amiga / desktop / web builds pass; iOS not built; René approved the sound by ear, not yet played in a
  game on the Amiga.
- **#28:** a lost life ends the falling bonus (before, the next bonus brick hit within ~2.4 s of play dropped
  nothing); one line in `cg_game.c`.
- **#27 (item 46):** bonus 15 opens a gate in the right bamboo (next level only, no
  left door); it stays through other catches, closes on a lost life and on NORMAL / HARD after 60 s (power tower).
  `cg_game.c` `gate_step` / `open_door` / `big_step`, `draw_gate` in `cg_render.c` and Amiga `game.c` (a step ~6..9
  raster lines). `make build` / `make test` pass; not yet played by René. Cheat key L toggles it.
- **#26 (item 61):** bonus 10 (extra life) no longer calls `clear_bonus`; the active bonus stays.
- **#25 (items 59, 60):** bonus 11 never shrinks the paddle. NORMAL / HARD: the enlarged paddle ends after 60 s of
  ball in play (`cg_game.c`: `enlarge`, `big_step`, `tower_show`; `BIG_BAND_F` 136 x `BIG_STEPS` 22, empty tower
  `BIG_END_F` 25 frames); the tower shows the time, then refills one band per frame.
- Last verified (tree of #26): `make test` (9545 + 35 checks) and `make amiga-build` pass; `build/amiga/crack.adf` is
  the normal build. No bench run (no drawing change); iOS / web not built. #25 / #26 not watched by Claude in a game.
- **#21–#24:** at most 5 lives, life icons rise / sink (`CG_LIFE_F`, `life_move`; Amiga `game.c draw_lives`); bonus 17
  always gives the second paddle (cheat key P); menu music fade; only stages A–G.
- **Hall of fame (2026-12-16, uncommitted on `feature/memory-layout`):** cheat key H (after C) sets the score for place 99 and Esc then goes to the name entry (Herby still walks in). `HIDEMO=1 port/scripts/amiga.sh` = disk straight into the name entry.
- `stash@{0}` = outdated (superseded by #21); René can `git stash drop` it.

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
- **Life icons frame cost (#24):** redrawing all icons with the CPU costs ~25 raster lines per step (rejected: 38 %
  of two-ball frames over 112). Now only the moving icon is blitted over a saved copy (`life_save`), ~8 lines per
  step (estimate). Stress test with the rise repeating nonstop: two balls 99 % 113.8, 1.37 % over 112 (last commit
  0.09 %); not re-measured with the sink. `draw_lives` must run before the balls save their boxes.
- **vbench runs in warp mode:** the video texture (and `SNAP=` / `worst*.ppm`) refreshes only about every 17 frames.
  For real consecutive frames set `Warp::NEVER` in `port/tools/amiga/bench/vbench.cpp`, `port/scripts/vamiga.sh`,
  then restore.
- **Desktop renderer:** `cg_render` draws the snapshot `g->view`; the life icons read `g->lives` / `g->life_move`
  directly (they move in phases that do not compose).
- **Power tower bands (measured on `art/game_frame.png`):** 23 boxes on screen for `pw_col[1..24]`: boxes 1..21 =
  `pw_col[2..22]`, boxes 22 and 23 both `pw_col[23]`; indices 1 and 24 colour no box. So level 23 = the tower looks
  empty (`BIG_EMPTY`).
- **Amiga memory:** code + data `$11000..$229D6` (since 2026-12-16 from `$11000`; 5.6 KB free below `$24000`; the disk
  program area is `$400..$13400`); BSS `$78000..$7B730` (2.0 KB free below `$7BF00`). Menu (picture cut to 320 x 200 on 2026-12-16): block `$40000..$4B118`, copper `$4E000`, empty-picture copy `$4E800..$58440`, staging
  buffer `MEM_M_SHOW` `$5B000..$64C40`. Intro 1 (bobs clipped at word borders, 2026-12-16): pages `$53000..$693C8` (2 x 5 x 44 x 207), 57 KB free after them. Intro 2 (same, 2026-12-16): pages `$5F000..$73370` (2 x 5 x 40 x 207), 19 KB free after them. Hall of fame (Herby clipped at word borders, 2026-12-16): screen `$5EC00` (5 x 40 x 200), text page `$69000`, copper `$76B00` (1300
  words, 335 colour events). Game: 124 KB free at `$4D360..$6C400`. Map: `port/amiga/game/memmap.h`,
  `check_memmap.py`.
- **#20 copper budgets (estimates, `COP_END` halts on overflow):** menu ~460 of `MCOP_N` 520 words, intro 2 ~280 of
  `COP2_N` 300.
- **Difficulties (#19):** `cg_game.c set_difficulty`; hosts must set `CgOptions.difficulty` (0 = EASY), tests' `opts()`
  too. EASY 32 px / 3.0 px, NORMAL 30 / 3.0, both without enemies; HARD 28 / 3.4 px with enemies.
- **#18 music hand-over:** song B runs on between menu and hall of fame; on the Amiga an exec VBL server
  (`music_irq.s music_vbl_on`) ticks it while the OS loads; `hw.c` leaves audio DMA / interrupts alone.
- **#17 magnet:** iOS paddle finger never holds the button (old docs were wrong) → "Arm Magnet" zone; Amiga pulse =
  4 copper words per frame in `update_copper` (`magnet_values`), no drawing cost.
- **Game font** is stylised: `C` looks like `<`, `3` like `>` (not a bug). Amiga game text: `game.c draw_text`.
- **#14:** the original's left-move branch tests `dy` instead of `dx` → moving left always steepened the ball.
- **Dead ends / artefacts:** `vbench` snapshots show row-by-row wipes in ~17-frame jumps (snapshot artefact, not the
  game). `vbench` with `VBENCH_CLICK=400,1800,3300` reaches the menu (START white at 3190) but later snapshots are
  black: it did not show a game (not resolved; check the game in vAmiga by hand). `CRACK_TEST_BONUS` once did not reach the headless tool (set `g.hold` directly). `ctool.sh` may not
  rebuild after `git stash` round trips (touch the source). `port/amiga/test/profile_game.py` no longer links
  (helper name collisions since 2026-12-05).
- **Other watchouts:** sprites (enemy, shot, falling bonus) draw in front of ball bobs; falling bonus has no shadow;
  on the Amiga one ball's shadow can darken the other; `gfx.bin` section 8
  and `lcnt` / `cur_d0` are unused leftovers; desktop: one double-wait present every 5–8 s (item 52).
- **Tools:** `vbench` runs any ADF with snapshots (`VBENCH_CLICK=400,1800 .buildtools/vamiga-*/build/vbench
  Kickstarts/kick13.rom build/amiga/crack.adf 3200 <out> 2400,3190` → menu). vAmiga keeps disk writes in its own
  copy; RetroShell reads `-1` as a flag (write `$-1`); vAmiga core is GPL v3, test tool only.

## Not yet seen / confirmed by René
- #25 tower countdown / refill and the 60 s; #26 in play; #24 rise / sink speed; #23 cheat key P.
- #22 fade by ear; #21 STAGE A..G; #20 menu and intro 2 in vAmiga; iOS not built since before #20.
- #19 difficulties, Amiga continue prompt, desktop Enter as click; #16 web / iOS; #15 5° aim; magnet pulse; #18 on the
  Amiga (also `FASTDISK=0`); #17 and iOS tap-to-close on a device (`make ios-run DEVICE=1 START="game --magnet"`).

## Exact next step
1. Nothing is in progress: René picks the next v2 item (or reports what they saw of #25 / #26). Then: read the item in
   `docs/GAMEPLAY_IMPROVEMENTS.md`, `git switch -c feature/<name>` from `v2`.
2. Candidates: High 5 (enemies, now HARD only), 7 + 37, 22, 39 (row clear animation: `cg_game.c brick_hit` type 14
   and Amiga `game.c` brick redraw); Medium 1, 3, 6, 9,
   11, 38; Low 53 (magnet hum). Also open in `docs/TODO.md`: remove the laser bonus, menu settings not saved, web
   sound hint, the #19 decisions ("v2 difficulties").
- Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders, vAmiga.
- Later drawing optimisation: interleaved bitplanes (1 blit per object) + double buffering; each bob ≈ 18 lines.
