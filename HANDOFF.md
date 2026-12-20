# Handoff (2026-12-20: grey brick work (item 62) merged on `v2`: #35 EASY hits, #36 cracks, #38 fade-out; bench repaired, fade on the blitter, OS gone after the boot, A1200 (#39); bonus brick symbols, flat grey brick (#40); EASY starts with 5 lives (#41))

Per-PR detail of v2 (#1–#31): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md`; earlier long forms of this file in git (`git show f331bc1:HANDOFF.md`).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** = improved version; PRs #1-#41 merged (squash, last code commit `7b3e1cb`).
  New work on `feature/<name>` from `v2`, PR back (René merges). All merged feature branches are deleted (local and GitHub). `stash@{0}` (`feature/music-fade`) is old; René can drop it.
- **Commits straight on `v2` after #34 (before #35, no PR), René to check in vAmiga / desktop:** (1) intro 1 shows intro 2's copyright
  text (`cg_intro1_render.c`, `make_gamedata.py`, HTML page; position OK), (2) `cg_intro2.c` without the comma operator (memory rule),
  (3) song B plays on from intro 2 into the menu (no stop, no volume fade): core `cg_intro2.c` (stop only if counter
     < 1051), `cg_flow.c` (menu stops it if MUSIC OFF); Amiga `intro2.c` (`song_b` flag) + `hw.c music_continue_irq()`
     (hand-ticked music handed to the VBL interrupt, so it runs through the menu's loads). `make test` + `make amiga-build`
     pass; **not heard** (vAmiga / desktop). VBL-for-all-of-intro-2 is an option in `docs/TODO.md`.
  (4) Amiga continue countdown flicker: `draw_continue` (`game.c`) redraws only the digit after the first draw. Cause is
     an estimate (whole prompt + shadow on the CPU > 50,000-cycle budget at each digit change), **not reproduced or
     measured**; build passes. René to check in vAmiga.
- **Grey brick (type 7), item 62, all merged, René: works on the desktop; not seen in vAmiga:**
  #35 EASY halves the hits (rounded up, min 2): `load_level`. #36 cracks by the damage taken: `brick_hit` keeps hits taken
  `z[190+cell]` and stage `z[366+cell]`, `cg_crack_tile[stage]` = tiles 7 / 10..12 (`make_game.py CRACK`, 13 tiles), no white
  shine on the grey brick any more; `brick_hit` must set `bricks_dirty` (the Amiga's `draw_bricks` only runs then; the flash used
  to). #38 fade-out on the last hit: cell empty at once, `z[542+cell]` counts 10..0 (`fade_step`), tile 12 with 5 nested random
  pixel masks `cg_fade_mask[5][8]`, rows shifted per brick (`cg_render.c build_layer` + `CgView.fade`; Amiga `draw_cell` tt 17..21).
  Grey hits over all stages: 2: 2349, 3: 1981, 4: 257, 5: 209, 6: 261, 7: 32, 8: 865. `original.sha256` updated (new tiles).
- **PR #39, merged (2026-12-20), bench and fade:** (1) `amiga.sh`: the `BENCH=1` build links only the game (no menu / intros / hall of fame;
  it was `$200` over the limit, now ends at about `$1C000`); `.data` / `.bss` size parsing also without padding. (2) Bench stamps in two
  slots (`game.c bench_publish`, `vbench.cpp`): drawings over 68 lines were mostly lost before (see Amiga bench below). (3) Fading grey
  brick drawn with one 3-source blit per plane (`draw_cell` tt 17..21): a cell 10 lines instead of 23, two at once 20 instead of 45.
  Compared with the CPU version in vAmiga (`vplay`, frames 985..1014): fade pictures identical. Not seen by René.
- **Same branch: the OS is shut down in the bootblock, program at `$1000` (was `$11000`).** Code + data end at
  `$13F74`, limit `$24000`: 64 KB free; `$7BF18..$80000` (16 KB) free as well. trackdisk still reads the program (into free memory, before
  the takeover), stack `$400..$1000`. Disk: program up to `$23400`, hall of fame list `$23400` (was `$13400`), files from `$24000`.
  Details and what was tested: `docs/C_CORE.md` "Boot". Frame times unchanged (bench). René: music fine in vAmiga. Not tested: a real Amiga, Kickstart 2+.
- **Own disk loader** (#33, `rawdisk.c`): every Amiga disk access is the own loader's, no OS fallback; hall of fame save
  removed (**raw writer open**, `docs/TODO.md` "Amiga: OS-free", old code in `2e5178f`); menu / hall of fame tick the
  music from our own VBL interrupt (`music_start_irq`, vector 27); preloads: only the music during intro 1 and the next
  level's picture (`docs/C_CORE.md` "Own disk loader"). Left of the OS: the bootblock's trackdisk read.
- Verified earlier (vAmiga, `vplay`): a full run with the own loader (`raw_ok` 12, `raw_fail` 0, music 1 tick per frame),
  `make amiga-loadtest`; not verified: a real drive, a damaged disk, the music by ear (`make test` 9290 + 35 checks pass).
- Next (open, `docs/TODO.md`): raw writer for the hall of fame; one common loader buffer in the freed memory;
  disk layout for the fastest loading (tracks aligned, files
  in load order, fewest cylinder changes; `docs/TODO.md` "Amiga: OS-free").

- **Bonus brick symbols + glint (items 37 / 38), PR #40, merged (2026-12-20):** `cg_game.c glint_step`
  (`glint_plan`: every brick once in 10 s, at most one per second; the step is kept in `fkeep[cell]`), `cg_render.c build_layer`, Amiga `draw_cell` tt 13..21 (fade codes moved to 33..37), tiles in
  `make_game.py BONUS_SYM`, `original.sha256` updated. `make test`, `emu_compare`, the Amiga row against the host pixel by pixel: ok. Bench
  against `04d21b5`: drawing +0.1 lines on average, over 112 unchanged (0.11 %), longest whole frame 310 of 313 (285 before).
  Same PR: the grey brick (type 7) flat, face colour 14 `#AAB` (`make_game.py GREY`); only the tiles changed. Not looked at in vAmiga.

- **EASY starts with 5 lives (item 63), PR #41, merged (2026-12-20):** `cg_game.c start_lives` (4 spare = 4 icons; NORMAL / HARD 3 lives,
  demo 1). 5 is also the limit (item 57), so on EASY bonus 10 / the score thresholds add nothing until a life is lost; continue
  (item 23) still gives 3 lives. `make test` (48388 + 35 checks) and `make amiga-build` pass; not looked at on screen.
- List clean-up (2026-12-20, `docs/GAMEPLAY_IMPROVEMENTS.md`): item 46 (door gate) moved to Done, item 30 (CRT look) removed, not needed (René).

## Key technical findings (verified, do not re-investigate)
- **Music file** (`converted/bin/Music.bin`, 112,640 bytes): still holds the original 68000 player (about 2.7 KB at
  `$2B8..$D6E`, not run; `cg_music.c` reads patterns / tables / samples by file offset). Samples `$19B4..$1B2F4`: 104.7
  of 106 KB are played by the two songs, so none can be dropped. Song-A-only samples 8.7 KB (A plays only in intro 2),
  B-only 72.5 KB, shared 23.5 KB. Stripping the code or splitting A needs an offset remapper; not worth it (tightest
  phase is intro 2 with 52 KB free, and none of it helps there).
- **Memory map** (`port/amiga/game/memmap.h`, `check_memmap.py` → `build/work/amiga/memmap.txt`, diagram in
  `docs/C_CORE.md`): intro 1 89 % used (with the music preload staged), intro 2 88 %, menu 65 %, hall of fame 85 %, game 77 %.
  (Percentages from before 2026-12-20.) Code + data `$1000..$13F74` (limit `$24000`), BSS `$78000..$7B998` (limit `$7BF00`). Packed loads read just below `$78000`.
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
- The 4 life icons at the start of an EASY game (#41).
- Menu with 200 rows and cheat key H in a game; #25 tower countdown, #26, #24, #23 cheat key P, #22 STAGE A..G,
  #19 difficulties, #18 music on the Amiga, #17 magnet on iOS device.

## Exact next step
0. Proposed next: item 7, the bonus symbols on the falling bonus (Amiga: hardware sprite, 16 x 13 pixels, 3 colours, 11 animation
   frames today): a proposal with a mock-up first. Still open: the flat grey brick in vAmiga, a real Amiga.
1. Then René picks the next item: read it in `docs/GAMEPLAY_IMPROVEMENTS.md`, `git switch -c feature/<name>` from `v2`.
   Candidates: High 5, 7, 22, 39 (`cg_game.c brick_hit` type 14, Amiga `game.c` brick redraw); Medium 3, 6, 11; Low 53. Open in `docs/TODO.md`: raw writer for the hall of fame, remove the laser
   bonus, menu settings not saved, web sound hint.
2. Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders, vAmiga.
