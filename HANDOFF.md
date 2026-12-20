# Handoff (2026-12-20: grey brick work (item 62) merged on `v2`: #35 EASY hits, #36 cracks, #38 fade-out; bench repaired, fade on the blitter, OS gone after the boot, A1200 (#39); bonus brick symbols, flat grey brick (#40); EASY starts with 5 lives (#41); all bricks fade out (#42); row clear as falling rubble (#43); no ball during the door slide-out (#44); falling bonus: catch area (#45), symbol coin (#46), fall speed and two at once (#47))

Per-PR detail of v2 (#1–#31): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md`; earlier long forms of this file in git (`git show f331bc1:HANDOFF.md`).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** = improved version; PRs #1-#47 merged (squash, last code
  commit `f30cd08`). New work on `feature/<name>` from `v2`, PR back (René merges). All merged feature branches are deleted.
  `stash@{0}` (`feature/music-fade`) is old; René can drop it.
- **#47 the bonus falls at half the ball's vertical speed at the hit, two at once (item 3):** `cg_game.c begin` / `move_fspr`, `CgFall fall[CG_FALLS]`;
  the ball is played first, the coin arrives when the ball is up again (not after a hit from above). A third bonus is lost.
  Amiga: sprites 4 / 5 and 0 / 1 as attached pairs (`fall_sprite`). Rejected (René): a coin waiting above the paddle, a
  second coin that falls later. Bench: longest whole frame 307 of 313, two balls over 112 lines 0.02 %.
- **#46 the falling bonus is a turning coin with its brick's symbol (item 7):** `make_game.py bonus_coin` (48 pictures, `gfx.bin` section 12),
  `cg_fall_pic`, half a turn in 40 frames. Light face only possible with an attached pair (colours 17..31; 29 / 30 are dark in
  every level). `MEM_G_TRACK` is now `$54000`, `MEM_G_NEXT` `$58000`. A rectangular tile was rejected (René).
- **#45 catch area of the falling bonus (item 64):** `fall_hit`: any touch plus 3 px, from the first touch, with the paddle's movement
  in the frame; before it was off-centre and late. Every catch counts. `make test` (79278 + 35 checks) passes with all three.
- **#44 no ball while the paddle leaves through the door (item 46):** balls and shadows are drawn only in `CG_PLAY`, not in `CG_SLIDE`
  (`cg_render.c compose`, Amiga `update_display`; drawing only). Falling bonus, shot and enemy stay visible. `make test` (new test
  `no_ball_while_the_paddle_leaves`) and `make amiga-build` pass; bench not run (play draws the same), not seen in vAmiga.
- **#43 the row clear as falling rubble (item 39)** on all platforms, while ball and paddle move on (halt only
  when the row was the last of the level). 4 small pieces per brick, on the Amiga 2 wide ones (`CG_RUB_WIDE`). `make test`, `make build` and both benches pass; details in `docs/GAMEPLAY_IMPROVEMENTS.md` item 39. Pause during the
  effect on the Amiga and a real Amiga not tested. Work arrays at `$7C000` (1.5 KB of the free 16 KB). Note: `flow_test` blend check fails with assets built with `CRACK_TEST_BONUS` (glints), not a bug.
- **#42 every destroyed brick fades out (item 62)**, not only the grey one; the row-clear type 14 has its
  own effect since #43. `cg_game.c fade_start` / `fade_step` (a list of at most 8 cells, one redraw per frame, never on top of a hit), Amiga `draw_cell`
  tt 33..37 with the tile in fk. Bench against `7b2ebe4`, two balls: average +0.9 lines, over 112 0.13 % -> 0.04 %, longest whole
  frame 302 of 313 (310 before). `make test` and `make amiga-build` pass.
- **#41 EASY starts with 5 lives (item 63):** `cg_game.c start_lives`. 5 is also the limit (item 57); continue (item 23) still gives 3.
  `make test` (48388 + 35 checks) and `make amiga-build` pass. Same day: item 46 to Done, item 30 (CRT look) removed (René).
- **#40 bonus brick symbols + glint (items 37 / 38), flat grey brick:** `glint_step`, `make_game.py BONUS_SYM` / `GREY`, Amiga
  `draw_cell` tt 13..21 (fade codes now 33..37). Bench against `04d21b5`: drawing +0.1 lines on average, over 112 unchanged
  (0.11 %), longest whole frame 310 of 313 (285 before).
- **#35 / #36 / #38 grey brick (item 62):** EASY halves the hits, cracks by the damage taken, random fade-out; details in
  `docs/GAMEPLAY_IMPROVEMENTS.md`. `brick_hit` must set `bricks_dirty` (the Amiga's `draw_bricks` only runs then). René: works on the desktop.
- **#39 OS shut down in the bootblock**, program at `$1000`, about 64 KB free for code and 16 KB at `$7BF18..$80000`; the bootblock's
  trackdisk read is all that is left of the OS (`docs/C_CORE.md` "Boot"). René: music fine in vAmiga. Same PR: the `BENCH=1` build
  links only the game, bench stamps in two slots, the fade on the blitter (a cell 10 lines instead of 23).
- **#33 own disk loader** (`rawdisk.c`): every Amiga disk access, no OS fallback; hall of fame save removed until there is a raw
  writer (old code in `2e5178f`). Full run and `make amiga-loadtest` verified in vAmiga; not a damaged disk.
- **Straight on `v2` after #34 (no PR), builds pass, not heard / seen:** intro 1 shows intro 2's copyright text; song B plays on from
  intro 2 into the menu (`cg_intro2.c`, `cg_flow.c`; Amiga `hw.c music_continue_irq`); the Amiga continue countdown redraws only
  the digit (`draw_continue`; the flicker's cause is an estimate, never reproduced or measured).

## Key technical findings (verified, do not re-investigate)
- **Music file** (`converted/bin/Music.bin`, 112,640 bytes): still holds the original 68000 player (about 2.7 KB at
  `$2B8..$D6E`, not run; `cg_music.c` reads patterns / tables / samples by file offset). Samples `$19B4..$1B2F4`: 104.7
  of 106 KB are played by the two songs, so none can be dropped. Song-A-only samples 8.7 KB (A plays only in intro 2),
  B-only 72.5 KB, shared 23.5 KB. Stripping the code or splitting A needs an offset remapper; not worth it (tightest
  phase is intro 2 with 52 KB free, and none of it helps there).
- **Memory map** (`port/amiga/game/memmap.h`, `check_memmap.py` → `build/work/amiga/memmap.txt`, diagram in
  `docs/C_CORE.md`): intro 1 89 % used (with the music preload staged), intro 2 88 %, menu 65 %, hall of fame 85 %, game 77 %.
  (Percentages from before 2026-12-20.) Code + data `$1000..$15428` (limit `$24000`), BSS `$78000..$7BECC` (limit `$7BF00`):
  **only 52 bytes of BSS left**, make room before adding variables (free: `$7BF18..$7C000`, `$7C600..$80000`; `TIMING` is at `$7BF00`). Packed loads read just below `$78000`.
  Only 512 KB chip RAM (`$0..$7FFFF`) are guaranteed on every target (not fast RAM, nothing above `$80000`).
- **Fade sync:** colours are rewritten after the fixed `wait_line` (245 menu / hall of fame, 285 intro 2), before the
  next frame's top; the hall-of-fame list (about 335 colour events) takes about half a frame, ahead of the copper.
  Read from the code, not measured with a beam-accurate emulator. 4-bit colours merge dither pairs when dark (at
  brightness 8/16 seven of 13 sky pairs collapse), which is why a short, linear fade looks best.
- **vbcc:** no `/17` (32-bit divide, link error `__divu`): use `(c*241)>>12`. No multiplications / indexed loops in
  drawing code (see CLAUDE.md cost model).
- **Blitter bob clipping:** the barrel shifter carries the previous word across rows, so a row's last word must be
  masked (`BLTALWM`; right cut `0xffff << s`); left clip: start at word −1 with `BLTAFWM = (1<<s)-1`.
- **Amiga bench** (`make amiga-bench`, 2026-12-20 with the blitter fade, HARD, 20,000 frames): two balls median 59.8 / 95 % 81.5 /
  99 % 95.0 / max 235.7 lines, 0.12 % over 112 (before the fade, #36: 59.8 / 81.8 / 94.2 / 232.8, 0.13 %); whole frame max 309 of 313.
  The worst are the row-clear brick (type 14) redraws. **Figures from before 2026-12-20 are too low at 95 % / 99 % / over 112:** a
  drawing over 68 lines ends after the frame boundary and the next one overwrote its stamps. A base before this change has one slot:
  vbench prints a WARNING with the number lost; for a fair comparison put the new `bench_publish` into the base.
  Grey brick load: `CRACK_TEST_BONUS="0:39,1:39,...,10:39"` (39 = type 7 with one hit) for the bench: max 127, one frame
  over 112 of 5,149 (without fade 3, CPU fade 5). vbench runs in warp mode (snapshots refresh every ~17 frames); consecutive real
  frames: `VPLAY_REALTIME=1 vplay`.
- **Dead ends:** `port/amiga/test/profile_game.py` no longer links (pre-existing, helper name collisions, verified
  again by stashing). `ctool.sh` may not rebuild after `git stash` round trips (touch the source). vbench with
  `VBENCH_CLICK` does not reliably reach a game; check games in vAmiga by hand.
- **Other:** game font `C` looks like `<`, `3` like `>` (not a bug); sprites draw in front of ball bobs; falling bonus
  has no shadow; vAmiga keeps disk writes in its own copy.

## Not yet seen / confirmed by René
- Fades by ear in vAmiga (menu, intro 2, hall of fame, game start) — he said "all good" for the desktop; intro 2
  clipping on the real blitter (12 of 160 frames match no old frame within ±3, probably timing).
- The falling bonus (#45-#47), by playing: catch area, coin and turn, fall speed (slowest about 3 s from row 5 with a flat
  ball), two coins; also in vAmiga and on a real Amiga.
- The door slide-out without the ball (#44), in vAmiga (cheat, then the next-level key).
- The falling rubble of a cleared row and its sound (item 39), desktop and vAmiga; a pause during it on the Amiga.
- The fade of the regular and bonus bricks (length `CG_FADE_F`, 10 frames), desktop and vAmiga.
- The 4 life icons at the start of an EASY game (#41); in vAmiga: the grey brick's cracks, fade and flat look, the bonus symbols.
- Menu with 200 rows and cheat key H in a game; #25 tower countdown, #26, #24, #23 cheat key P, #22 STAGE A..G,
  #19 difficulties, #18 music on the Amiga, #17 magnet on iOS device.

## Exact next step
0. Nothing in work. The three bonus issues (catch area, type not visible, fall speed) are done (#45-#47); tune after playing if
   needed: `CG_FALL_HALF` (turn), `begin` (fall speed). Still open: the brick fade and the flat grey brick in vAmiga, a real Amiga.
1. Then René picks the next item: read it in `docs/GAMEPLAY_IMPROVEMENTS.md`, `git switch -c feature/<name>` from `v2`.
   Candidates: High 5, 22; Medium 6, 11; Low 53. Show a proposal first, write code only after René's OK.
   Open in `docs/TODO.md`: raw writer for the hall of fame, one common loader buffer in the freed memory, disk layout for the
   fastest loading, remove the laser bonus, menu settings not saved, web sound hint.
2. Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders, vAmiga.
