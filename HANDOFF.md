# Handoff (2026-12-18: memory layout trim, branch `feature/memory-layout-trim`)

Per-PR detail of v2 (#1–#31): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md`; earlier long forms of this file in git (`git show f331bc1:HANDOFF.md`).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** at `f331bc1` (#31); PRs #1–#31 merged
  (squash). New work on `feature/<name>` from `v2`, PR back. Merged `feature/*` branches on the remote can be deleted
  when René says so. `stash@{0}` (`feature/music-fade`, "item 19 move") is old; René can drop it.
- **`feature/memory-layout-trim`** (PR into `v2`, 2026-12-17/18):
  1. Intro 1 / intro 2 / hall of fame data blocks trimmed (boxed bobs: `box_sheet`, `trimmed_sheet`,
     `trimmed_planar` in `make_gamedata.py`; pages cut to 207 rows) and the pages packed: intro 1 block 166 → 104 KB,
     intro 2 105 → 101 KB, hall of fame 126 → 91 KB.
  2. v2: the menu, intro 2 and the hall of fame fade in / out (no row effects, all targets); the menu's staging buffer is
     gone. Fade = +1 / −1 per 4-bit colour component per frame (`cg_fade_comp`, `cg_fade_rgb` in `cg_game.c`); on the
     Amiga the copper list is kept at full brightness in a copy (`MEM_M_COPB`, `MEM_H_COPB`) and the colour moves are
     rewritten when the step changes (`fmap`).
  3. v2: a game starts with the 16-frame fade in of a level change (`hell_play`, no power-tower restore).
  4. Amiga: the explosion frames are stored as their used rows only (10,368 → 2,376 bytes).
  5. `docs/C_CORE.md`: memory map and per-phase addresses brought up to date.
  6. NussFangen.wav and the Battle-mode sprite sheets (`bomb.png`, `enemy_rotate.png`) removed from `converted/`
     (`cut_sounds.py`, `slice_sprites.py` skip them; nothing read them).
- Verified: `make test` (9290 checks + 35), `make check-assets`, `make amiga-build` (code `$11000..$229B6`, BSS to
  `$7B788`, memmap check ok), `test_intros.py`, `test_hiscore.py`; René: "all good" on the fades and the game start.
  Not verified: the new blits on real vAmiga timing beyond that, `make amiga-bench` not re-run, iOS not built.
- Sound effects checked against `game.s` (2026-12-18): every event of the one-player game matches (sample, channel,
  frames, period). Only Battle mode is missing (`SoundOn5`, bomb shot `SoundOn4`): gone, not needed.

## Key technical findings (verified, do not re-investigate)
- **Music file** (`converted/bin/Music.bin`, 112,640 bytes): still holds the original 68000 player (about 2.7 KB at
  `$2B8..$D6E`, not run; `cg_music.c` reads patterns / tables / samples by file offset). Samples `$19B4..$1B2F4`: 104.7
  of 106 KB are played by the two songs, so none can be dropped. Song-A-only samples 8.7 KB (A plays only in intro 2),
  B-only 72.5 KB, shared 23.5 KB. Stripping the code or splitting A needs an offset remapper; not worth it (tightest
  phase is intro 2 with 52 KB free, and none of it helps there).
- **Memory map** (`port/amiga/game/memmap.h`, `check_memmap.py` → `build/work/amiga/memmap.txt`, diagram in
  `docs/C_CORE.md`): intro 1 64 % used, intro 2 88 %, menu 65 %, hall of fame 85 %, game 77 %. Code + data
  `$11000..$229B6` (limit `$24000`), BSS `$78000..$7B788` (limit `$7BF00`). Packed loads read just below `$78000`.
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
