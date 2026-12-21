# Handoff (2026-12-21: Amiga mouse: vAmiga velocity 66 % + key T mouse display (#48); menu pointer, a stone hammer (#49 / #50); EASY paddle pull and slower low balls (#51); menu pointer speed, STAGE buttons, spacing (#52))

Per-PR detail of v2: the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section), the done log in
`docs/TODO.md`; earlier long forms of this file in git (`git show f331bc1:HANDOFF.md`, `git show 04ee97b:HANDOFF.md` for #35-#47).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** = improved version; PRs #1-#52 merged (squash, last
  commit `138934b`). New work on `feature/<name>` from `v2`, PR back (René merges). `stash@{0}` (`feature/music-fade`) is old.
  All merged feature branches are deleted (local + origin).
  **Stacked PRs:** GitHub did not retarget #49 to `v2` after #48 was merged (it went into `feature/mouse-input`; #50 fixed it).
  Prefer one PR per branch from `v2`, or tell René to change the base before merging.
- **#52 menu easier to use (René 2026-12-21):** Amiga pointer 2 counts = 1 px (odd count carried), 2× from `PTR_FAST` = 10
  counts per frame (`menu.c`; was 1 count = 1 px, 1.5× from 6). STAGE (core `cg_menu.c`, all targets): a press steps at once,
  left on / right back, going round; held: on after 20 frames (`STAGE_HOLD`), faster, stops at A / G (before: left back, and a
  click under 6 frames did nothing). Layout: lines 20 px apart (`CG_MENU_LINE_H`), bands centred (`CG_MENU_BAND_UP` 5), gap
  before STAGE 10 px (`CG_MENU_GAP`, was an empty line); iOS STAGE tap area y 89..<109 (`GameView.swift`, hard-coded).
  Checked in a desktop render; not yet in vAmiga, iOS not built.
- **#51 catch help (items 65, 66), logic only (`cg_game.c`):** EASY: `pull_step` moves the paddle up to 4 px (1 px per frame)
  towards a ball that lands within 6 frames and would miss by at most 4 px, then back under the hand; `hand_x` = the hand,
  `mous_x` = hand + `pull`, `dist` uses the hand only; hit window to y 183 (`PAD_Y1_EASY`). EASY / NORMAL: `low_slow` after a
  brick reflection that turns the ball down: at least 24 / 18 frames to the paddle line, down to 2 / 2.5 px per frame (fewer
  sub-steps, `slow` / `sacc` per ball); not after a side wall (René); back to full speed flying up. Tests `easy_paddle_pull`,
  `low_ball_slowed`. René: the pull played on EASY (3 levels, not noticeable, as intended); the slowdown not played yet.
  Tuning constants at the top of `cg_game.c` (`PULL_*`, `PAD_Y1_EASY`, `SLOW_*`).
- **#48 paddle jumped the wrong way on fast moves (vAmiga):** `amiga_run.sh` writes `try mouse1 set VELOCITY ${MOUSEVEL:-66}`
  into the workspace (Makefile passes `MOUSEVEL`, `docs/BUILD.md`). René: 66 % feels right. Amiga game: key T cycles off /
  timing / mouse; mouse mode = POINTS `MMXXXWW` per second (frames with movement of 50, most counts in a frame, frames with
  100+ counts). The mouse display is not yet used by René; the slow-move imprecision (b) was not analysed further.
- **#50 (= #49) Amiga menu pointer:** `menu.c`: `px, py` from both counters (signed 8-bit deltas; speed since #52 above), clamped to 320 × 200; `cg_menu_pointer` / `cg_menu_down(px, py)` as the desktop (click beside the items =
  nothing); cursor up / down = `CG_MK_UP` / `DOWN`; the zone code (`suber`, `cg_menu_select`) is gone. Pointer = a stone hammer
  (`PTR_ART`, 16 × 15, `PTR_FLIP 1` = head top left, hot spot the head's tip `PTR_HX` / `PTR_HY`), sprites 6 + 7 attached at
  `MEM_M_PTR` `$4E410` (136 bytes); colours 19 / 25 / 21 (picture) + 20 / 30 / 31 (unused by the picture, set in the copper).
  René: look (mirrored) and speed OK in vAmiga. `vplay` script action `f:move:<dx>:<dy>`.
- **#45-#47 falling bonus** (catch area, turning symbol coin, half the ball's vertical speed, two at once): played by René only
  partly; tune `CG_FALL_HALF` (turn), `begin` (fall speed). **#35-#44:** grey brick (EASY hits, cracks, fade), OS gone after the
  boot (#39), bonus symbols (#40), EASY 5 lives (#41), all bricks fade (#42), row clear as rubble (#43), no ball in the door
  slide-out (#44): details in `docs/GAMEPLAY_IMPROVEMENTS.md` and the PRs.
- **Build:** `make amiga-build` on `feature/menu-pointer-stage` (= `v2` after #52) passes: code + data `$1000..$15EC8` (limit
  `$24000`), BSS `$78000..$7BED8`. No bench run (no game drawing change). `make test` passes (79,303 + 35 checks).

## Key technical findings (verified, do not re-investigate)
- **Music file** (`converted/bin/Music.bin`, 112,640 bytes): still holds the original 68000 player (about 2.7 KB at
  `$2B8..$D6E`, not run; `cg_music.c` reads patterns / tables / samples by file offset). Samples `$19B4..$1B2F4`: 104.7
  of 106 KB are played by the two songs, so none can be dropped. Song-A-only samples 8.7 KB (A plays only in intro 2),
  B-only 72.5 KB, shared 23.5 KB. Stripping the code or splitting A needs an offset remapper; not worth it (tightest
  phase is intro 2 with 52 KB free, and none of it helps there).
- **Memory map** (`port/amiga/game/memmap.h`, `check_memmap.py` → `build/work/amiga/memmap.txt`, diagram in
  `docs/C_CORE.md`): intro 1 89 % used (with the music preload staged), intro 2 88 %, menu 65 %, hall of fame 85 %, game 77 %.
  (Percentages from before 2026-12-20.) Code + data `$1000..$15EC8` (limit `$24000`), BSS `$78000..$7BED8` (limit `$7BF00`, after #52):
  **only 40 bytes of BSS left**, make room before adding variables (free: `$7BF18..$7C000`, `$7C600..$80000`; `TIMING` is at `$7BF00`). Packed loads read just below `$78000`.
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
- **Amiga mouse in vAmiga** (pinned source `.buildtools/vamiga-6691bdd`, `Mouse.cpp` / `ControlPort.cpp`): each host mouse event adds
  `delta × MOUSE.VELOCITY/100` to the counter at once, no limit; the game reads `JOY0DAT` once per frame, so > 127 counts in a
  frame wrap (8 bits) and reverse the move. Reading more often does not help (one jump per event). Guessing the direction from
  the last frame was tried and rejected: it flips real fast turns (push against an edge, then sweep back). RetroShell:
  `mouse1 set VELOCITY <n>`. Real Amiga: needs about 80 cm/s, practically never.
- **Menu copper (Amiga):** colour 13 and **27** carry the side gradients (44 / 41 moves per frame), 28 changes 5 times, 26 / 29 are
  the item texts; the original also set 31 at lines 56 / 128 (now dropped). Free and constant for sprites: 20, 30, 31 (unused by
  `art/menu_stone.png`). Sprite position as the game: `h = x + 129` (half pixel in word 1), `v = y + $2C`.
- **Checking the Amiga menu without René:** `vplay` with `"600:click,1000:click,2200:click"` reaches the menu by frame ~2850;
  then `f:move:dx:dy`, `f:click`, snapshots (texture 1824 px wide: crop x 560..1500, stretch y × 4). vplay runs at velocity 100.
- **Dead ends:** `port/amiga/test/profile_game.py` no longer links (pre-existing, helper name collisions, verified
  again by stashing). `ctool.sh` may not rebuild after `git stash` round trips (touch the source). vbench with
  `VBENCH_CLICK` does not reliably reach a game; check games in vAmiga by hand.
- **Other:** game font `C` looks like `<`, `3` like `>` (not a bug); sprites draw in front of ball bobs; falling bonus
  has no shadow; vAmiga keeps disk writes in its own copy.

## Not yet seen / confirmed by René
- The low-ball slowdown of #51 (EASY / NORMAL), the paddle pull on the Amiga.
- #52 in vAmiga: the menu pointer's new speed, STAGE clicks, the new spacing; the iOS build with the moved STAGE tap area.
- Key T mouse display in a game; the hammer pointer and the falling bonus (#45-#47) on a real Amiga.
- vAmiga: fades by ear (menu, intro 2, hall of fame, game start; desktop "all good"), the door slide-out without the ball
  (#44), the rubble of a cleared row and its sound (item 39, also a pause during it), the brick fade (`CG_FADE_F`), the grey
  brick's cracks / fade / flat look, the bonus symbols, the 4 life icons of an EASY start (#41).
- Older: menu with 200 rows, cheat key H, #25 tower countdown, #26, #24, #23 cheat key P, #22 STAGE A..G, #19 difficulties,
  #18 music on the Amiga, #17 magnet on an iOS device.

## Exact next step
0. Nothing in work.
1. René picks the next item: read it in `docs/GAMEPLAY_IMPROVEMENTS.md`, `git switch -c feature/<name>` from `v2`.
   Candidates: High 5, 22; Medium 6, 11; Low 53. Show a proposal first, write code only after René's OK.
   Open in `docs/TODO.md` (new 2026-12-21): the auto bonus paddle shall glide, not jump (proposal written there, open:
   also the way back under the pointer?); a drawing error in the hall of fame name entry (René to give details).
   Also open: slow paddle moves feel imprecise in vAmiga (use key T mouse mode first), the hall of fame's mouse
   scrolling (vertical counter), raw writer for the hall of fame, common loader buffer, disk layout, improved laser bonus (several shots, full width on EASY),
   menu settings not saved, web sound hint.
2. Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders, vAmiga.
