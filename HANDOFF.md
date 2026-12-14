# Handoff (2026-12-14: 5-life cap and life icon animation merged, #24)

Per-PR detail of v2 (#1–#24): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md`; earlier long forms of this file in git (`git show 7ea2b9f:HANDOFF.md`, up to #17).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** at `0e6eb01` (#24), local = remote; PRs
  #1–#24 merged (squash). New work on `feature/<name>` from `v2`, PR back. `feature/music-fade` and
  `feature/no-reverse-paddle` (local and remote) are merged and can be deleted when René says so.
  `HANDOFF.md` / `docs/TODO.md` of this handoff are not committed.
- **#24 (items 57, 58):** at most 5 lives (`SPARE_MAX` = 4 icons, bonus 10 and score thresholds); a new life icon
  rises from below the screen, a lost one sinks (`CG_LIFE_F` 18 frames, `life_move` > 0 rise / < 0 sink,
  `cg_game.c`; `cg_render.c`; Amiga `game.c draw_lives`). `make test` (229 + 35 checks) passes; rise and sink seen in
  vAmiga snapshots, not yet by René in motion. `build/amiga/crack.adf` was last built with test bricks
  (`CRACK_TEST_BONUS="1:10,3:10,5:10,7:10,9:10"`); `make amiga-build` gives the normal one.
- **#23 (item 32):** bonus 17 always gives the second paddle; cheat key P turns it on / off (not tried in a game).
- **#22 (item 56):** menu music fades out over the 50-frame wipe into game / demo (`cg_menu_music_volume`). Not heard.
- **#21 (item 19):** only stages A–G (menu, iOS, C builds, Amiga disk; `converted/` and HTML keep 15).
- `stash@{0}` = outdated (superseded by #21); René can `git stash drop` it.
- v2 also has: dithered sky gradients (#20), ball shadow, power tower fade, `make amiga-bench`, menu rework, no
  coconut game, v2 artwork, new ball model (`docs/BALL_MODEL.md`), armed magnet, hall of fame scroll / wipes,
  difficulties + continue. iOS not built since before #20.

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
- **Amiga memory:** code + data `$12000..$2248A` (7 KB free below `$24000`); BSS `$78000..$7B65C` (2.2 KB free
  below `$7BF00`). Menu: block `$40000..$4DB54`, copper `$4E000`, empty-picture copy `$4E800..$5B000`, opening
  screen `MEM_M_SHOW` `$5B000..$64C40`. Hall of fame: screen `$5EC00`, text page `$6D800`, copper `$76B00` (1300
  words, 335 colour events). Game: 124 KB free at `$4D360..$6C400`. Map: `port/amiga/game/memmap.h`,
  `check_memmap.py`.
- **#20 copper budgets (estimates, `COP_END` halts on overflow):** menu about 460 of `MCOP_N` 520 words, intro 2
  about 280 of `COP2_N` 300. Intro 2's sky effect is small (trees break the sky up); more colour was not tried.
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
  on the Amiga one ball's shadow can darken the other; bonus 15 (door) has no cue (item 46); `gfx.bin` section 8
  and `lcnt` / `cur_d0` are unused leftovers; desktop: one double-wait present every 5–8 s (item 52).
- **Tools:** `vbench` runs any ADF with snapshots (`VBENCH_CLICK=400,1800 .buildtools/vamiga-*/build/vbench
  Kickstarts/kick13.rom build/amiga/crack.adf 3200 <out> 2400,3190` → menu). vAmiga keeps disk writes in its own
  copy; RetroShell reads `-1` as a flag (write `$-1`); vAmiga core is GPL v3, test tool only.

## Not yet seen / confirmed by René
- #24 rise / sink speed in play (desktop, Amiga); #23 cheat key P.
- #22 fade by ear (`make desktop-run START=menu`, `make amiga-run`); #21 STAGE A..G in the menu.
- #20: menu and intro 2 in vAmiga, intro 2 during reveal and fade; iOS build.
- #19 in play: the three difficulties; the continue prompt on the Amiga; Enter as "click" on the desktop.
- #16 on web / iOS; 5° aim jump (#15); magnet pulse in vAmiga; #18 on the Amiga and its music by ear (also
  `FASTDISK=0`); #17 and iOS tap-to-close on a device (`make ios-run DEVICE=1 START="game --magnet"`).

## Exact next step
1. René picks the next v2 item (nothing is in progress). Then: read the item in `docs/GAMEPLAY_IMPROVEMENTS.md`, `git switch -c feature/<name>` from `v2`.
2. Candidates: High 5 (enemies, now HARD only), 7 + 37, 22, 39 (row clear animation: `cg_game.c brick_hit` type 14
   and Amiga `game.c` brick redraw), 46; Medium 1, 3, 6, 9,
   11, 38; Low 53 (magnet hum). Also open in `docs/TODO.md`: remove the laser bonus, menu settings not saved, web
   sound hint, the #19 decisions ("v2 difficulties").
- Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders, vAmiga.
- Later drawing optimisation: interleaved bitplanes (1 blit per object) + double buffering; each bob ≈ 18 lines.
