# Handoff (2026-12-20: `feature/easy-fewer-hits` (item 62) pushed; own disk loader merged (#33), intro / music polish on `v2`)

Per-PR detail of v2 (#1–#31): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md`; earlier long forms of this file in git (`git show f331bc1:HANDOFF.md`).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** = improved version; PRs #1-#34 merged (squash).
  New work on `feature/<name>` from `v2`, PR back (René merges). `stash@{0}` (`feature/music-fade`) is old; René can drop it.
- **Commits straight on `v2` after #34, pushed (HEAD `6093f77`), all uncompared with a PR:**
  1. Intro 1 shows intro 2's copyright text ("   © 1988-95 by René Straub"): `cg_intro1_render.c` (text 0),
     `make_gamedata.py`, HTML reference `port/web/intro1/index.html`. René: position OK.
  2. `cg_intro2.c` no comma operator (`-Wcomma`); rule saved in memory (never use `a = 1, b = 2;`).
  3. Song B plays on from intro 2 into the menu (no stop, no volume fade): core `cg_intro2.c` (stop only if counter
     < 1051), `cg_flow.c` (menu stops it if MUSIC OFF); Amiga `intro2.c` (`song_b` flag) + `hw.c music_continue_irq()`
     (hand-ticked music handed to the VBL interrupt, so it runs through the menu's loads). `make test` + `make amiga-build`
     pass; **not heard** (vAmiga / desktop). VBL-for-all-of-intro-2 is an option in `docs/TODO.md`.
  4. Amiga continue countdown flicker: `draw_continue` (`game.c`) redraws only the digit after the first draw. Cause is
     an estimate (whole prompt + shadow on the CPU > 50,000-cycle budget at each digit change), **not reproduced or
     measured**; build passes. René to check in vAmiga.
- **Merged #35 (`feature/easy-fewer-hits`, 2026-12-20, item 62): on EASY a grey brick (type 7) needs half its hits, rounded up,
  at least 2 (2,3,4 -> 2; 5,6 -> 3; 7,8 -> 4): `cg_game.c load_level` rewrites the counter (cell bits 5..7, 0 = 8; each hit
  `-32` in `brick_hit`). Tested by René on the desktop (4-hit row: 2 hits on EASY, 4 on NORMAL); `make test` passes. The
  Amiga takes it from the core, not run there. Data: grey bricks over all stages need 2: 2349, 3: 1981, 4: 257, 5: 209,
  6: 261, 7: 32, 8: 865 (most 8-hit: levels 30..32 of stages N / O). The test hook (`CRACK_TEST_HITS`) was removed again.
- **Own disk loader** (#33, `rawdisk.c`): every Amiga disk access is the own loader's, no OS fallback; hall of fame save
  removed (**raw writer open**, `docs/TODO.md` "Amiga: OS-free", old code in `2e5178f`); menu / hall of fame tick the
  music from our own VBL interrupt (`music_start_irq`, vector 27); preloads: only the music during intro 1 and the next
  level's picture (`docs/C_CORE.md` "Own disk loader"). Left of the OS: bootblock (trackdisk read, `AllocAbs`), `Forbid`,
  `Supervisor()` for the VBR.
- Verified (vAmiga, `vplay`): a full run (intros, menu, hall of fame and back, game, Esc, menu): `raw_ok` 12, `raw_fail` 0,
  blocks identical to the OS path; music ticks exactly 1 per frame through all transitions; retries by fault injection;
  `make amiga-loadtest` (7 tests), `make amiga-bench` runs. Not verified: a real drive and the loader error paths with
  a damaged disk; the music by ear; `test_intros.py` / `test_hiscore.py` not re-run (`make test` passes 9290 + 35 checks after the intro 2 music change).
- Next (open, `docs/TODO.md`): raw writer for the hall of fame; bootblock without trackdisk (1 KB stage, own supervisor
  stack, memory `$400..$7FFFF` only, kill the OS); one common loader buffer in the freed low memory; then use the freed
  memory (the OS area below `$11000` and above `$7C000`); disk layout for the fastest loading (tracks aligned, files
  in load order, fewest cylinder changes; `docs/TODO.md` "Amiga: OS-free").

## Key technical findings (verified, do not re-investigate)
- **Music file** (`converted/bin/Music.bin`, 112,640 bytes): still holds the original 68000 player (about 2.7 KB at
  `$2B8..$D6E`, not run; `cg_music.c` reads patterns / tables / samples by file offset). Samples `$19B4..$1B2F4`: 104.7
  of 106 KB are played by the two songs, so none can be dropped. Song-A-only samples 8.7 KB (A plays only in intro 2),
  B-only 72.5 KB, shared 23.5 KB. Stripping the code or splitting A needs an offset remapper; not worth it (tightest
  phase is intro 2 with 52 KB free, and none of it helps there).
- **Memory map** (`port/amiga/game/memmap.h`, `check_memmap.py` → `build/work/amiga/memmap.txt`, diagram in
  `docs/C_CORE.md`): intro 1 89 % used (with the music preload staged), intro 2 88 %, menu 65 %, hall of fame 85 %, game 77 %.
  Code + data `$11000..$229A0` (limit `$24000`), BSS `$78000..$7B78C` (limit `$7BF00`). Packed loads read just below `$78000`.
  Only 512 KB chip RAM (`$0..$7FFFF`) are guaranteed on every target (not fast RAM, nothing above `$80000`).
- **Fade sync:** colours are rewritten after the fixed `wait_line` (245 menu / hall of fame, 285 intro 2), before the
  next frame's top; the hall-of-fame list (about 335 colour events) takes about half a frame, ahead of the copper.
  Read from the code, not measured with a beam-accurate emulator. 4-bit colours merge dither pairs when dark (at
  brightness 8/16 seven of 13 sky pairs collapse), which is why a short, linear fade looks best.
- **vbcc:** no `/17` (32-bit divide, link error `__divu`): use `(c*241)>>12`. No multiplications / indexed loops in
  drawing code (see CLAUDE.md cost model).
- **Blitter bob clipping:** the barrel shifter carries the previous word across rows, so a row's last word must be
  masked (`BLTALWM`; right cut `0xffff << s`); left clip: start at word −1 with `BLTAFWM = (1<<s)-1`.
- **Amiga bench** (`make amiga-bench`, after #9, HARD): drawing one ball median 41.1 / max 63.8 lines, two balls median
  58.9 / max 127.3 (0.04 % over 112); whole frame max 316 of 313 (2 of 18,038 two-ball frames). Row-clear brick
  (type 14) redraws are the over-limit frames. vbench runs in warp mode (snapshots refresh every ~17 frames; set
  `Warp::NEVER` in `port/tools/amiga/bench/vbench.cpp` for real frames).
- **Dead ends:** `port/amiga/test/profile_game.py` no longer links (pre-existing, helper name collisions, verified
  again by stashing). `ctool.sh` may not rebuild after `git stash` round trips (touch the source). vbench with
  `VBENCH_CLICK` does not reliably reach a game; check games in vAmiga by hand.
- **Other:** game font `C` looks like `<`, `3` like `>` (not a bug); sprites draw in front of ball bobs; falling bonus
  has no shadow; vAmiga keeps disk writes in its own copy.

## Not yet seen / confirmed by René
- Fades by ear in vAmiga (menu, intro 2, hall of fame, game start) — he said "all good" for the desktop; intro 2
  clipping on the real blitter (12 of 160 frames match no old frame within ±3, probably timing).
- Menu with 200 rows and cheat key H in a game; #25 tower countdown, #26, #24, #23 cheat key P, #22 STAGE A..G,
  #19 difficulties, #18 music on the Amiga, #17 magnet on iOS device.

## Exact next step
0. `feature/brick-cracks` (from `v2`, not committed; René: "works" on the desktop): cracks on the grey brick by the damage taken (item 62:
   `brick_hit` stage in `z[366+cell]`, `cg_crack_tile`, tiles 10..12, no white shine on the grey brick any more (`create_flash`, `brick_hit`), Amiga `brick_cell`).
   `make test`, desktop + Amiga build pass; not seen in vAmiga. **`BENCH=1` build is over the code limit by ~`$60`** (it was
   exactly full before; normal build has `$1DC` spare): `make amiga-bench` fails the memmap check until ~100 bytes of bench-only
   code are trimmed (already done: `bench_input` / `bench_now` without divide / multiply; idea: no `game_key` in the bench).
   The drawing cost is unchanged (bench run before the damage logic: no difference).
0b. `feature/brick-fade` (stacked on `feature/brick-cracks`, PR #36 unmerged; not committed): destroyed grey brick dissolves (dither,
   10 frames; item 62): `cg_game.c fade_step`, `cg_render.c`, Amiga `draw_fade`. Headless-checked only. **Normal Amiga build: `$3C`
   bytes of code space left; `BENCH=1` build over the limit** -> trim code before the next Amiga change; measure the fade's cost
   (`make amiga-bench`, a gray brick destroyed per frame in the test) once the bench builds again.
1. René checks in vAmiga / desktop: (a) the continue countdown no longer flickers (if it still does: ask whether at every
   digit change or always; profile `draw_continue` with the beam stamps), (b) song B continues from intro 2 into the menu
   without a restart or a stall during the menu load, (c) intro 1 copyright line.
2. Then René picks the next item: read it in `docs/GAMEPLAY_IMPROVEMENTS.md`, `git switch -c feature/<name>` from `v2`.
   Candidates: High 5, 7 + 37, 22, 39 (`cg_game.c brick_hit` type 14, Amiga `game.c` brick redraw); Medium 1, 3, 6, 9,
   11, 38; Low 53. Open in `docs/TODO.md`: raw writer for the hall of fame, bootblock without trackdisk, remove the laser
   bonus, menu settings not saved, web sound hint.
3. Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders, vAmiga.
