# Handoff (2026-12-19: own disk loader, OS-free preparation, branch `feature/loading-time`)

Per-PR detail of v2 (#1–#31): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md`; earlier long forms of this file in git (`git show f331bc1:HANDOFF.md`).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** = improved version; PRs #1-#32 merged (squash).
  New work on `feature/<name>` from `v2`, PR back (René merges). `stash@{0}` (`feature/music-fade`) is old; René can drop it.
- **`feature/loading-time`** (from `v2` at `4b18c9d`, closed 2026-12-19, ready for a PR; commits `7c4488c` .. `50bcdf7` +
  the docs commit): the Amiga version uses the own disk loader (`rawdisk.c`) for every disk access, so the OS can be shut
  off later. Goal (René): the OS gone, its memory for the game; load times are secondary.
  1. Every read is the own loader's (`load_packed`, `load_block`, `disk_read`, `bg_*`; blocking, the black copper list shows;
     3 retries then the red screen). No OS fallback, `sys_release`, `td_*`, `disk_keep`, `gfx_open` are gone.
  2. The hall of fame save is removed (new names stay in memory until a reset): **a raw writer is open**, see `docs/TODO.md`
     "Amiga: OS-free" (old code in `2e5178f`).
  3. The menu and the hall of fame tick the music from our own vertical blank interrupt (`music_start_irq`, vector 27);
     intro 2 still ticks by hand.
  4. Preloads (documented in `docs/C_CORE.md`, "Own disk loader", table "What is loaded when"): only the music during
     intro 1 and the next level's picture during a level change. The menu / game block preloads were deleted again.
  5. Left of the OS: the bootblock (trackdisk read of the program, `AllocAbs`), `Forbid`, `Supervisor()` for the VBR.
- Verified (vAmiga, `vplay`): a full run (intros, menu, hall of fame and back, game, Esc, menu): `raw_ok` 12, `raw_fail` 0,
  blocks identical to the OS path; music ticks exactly 1 per frame through all transitions; retries by fault injection;
  `make amiga-loadtest` (7 tests), `make amiga-bench` runs. Not verified: a real drive and the loader error paths with
  a damaged disk; the music by ear; `make test` / `test_intros.py` / `test_hiscore.py` not re-run (the PROFILE builds compile).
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
1. Merge the PR `feature/memory-layout-trim` into `v2` when René says so; then pull `v2`.
2. René picks the next v2 item: read it in `docs/GAMEPLAY_IMPROVEMENTS.md`, `git switch -c feature/<name>` from `v2`.
   Candidates: High 5, 7 + 37, 22, 39 (`cg_game.c brick_hit` type 14, Amiga `game.c` brick redraw); Medium 1, 3, 6, 9,
   11, 38; Low 53. Also open in `docs/TODO.md`: remove the laser bonus, menu settings not saved, web sound hint.
3. Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders, vAmiga.
