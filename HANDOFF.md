# Handoff (2026-12-10, ball shadow feature merged into v2)

## Completed & verified
- **Faithful version released:** `v1.0.0` (tag on `main`, GitHub release with `crack-1.0.0.adf`, web zip, macOS
  zip). All screens and the flow (intro 1 → intro 2 → menu → game → hall of fame; idle demo / hall of fame; coconut
  game; bonuses 9–17; enemies) run on the C core on desktop, iOS (simulator + device), web (WASM) and Amiga (vAmiga,
  A500 512 KB). CI (macOS runner): `make setup build test check-assets` green.
- **Asset pipeline:** `converted/` (indexed PNG / JSON / WAV / MP3, reproducible by `make converted`) → `custom/`
  overrides → `build/assets` made by every build (not in git); `ORIGINAL=1` + `tools/assets/original.sha256` keep
  the faithful version checked.
- **Branch model:** `v2` (improved version) pushed; features on `feature/<name>` from `v2`, merged back by PR.

## Done: ball shadow (PR #1 `feature/ball-shadow`, merged into `v2` 2026-12-10, `0d4a9f4`; branch deleted)
- C core `cg_render.c`: the ball is a **bob** (playfield colours 17–19, keeps the EHB shadow bit) with a shadow
  2 right / 2 down, behind ball and paddles, clipped to the field (x 32..207). Two-ball bonus covered (tested
  headless). Desktop / web look approved.
- Amiga `game.c`: same with the blitter — per ball a save-under box (6 planes, 9 rows × 2 words, put back first next
  frame), shadow on plane 6, paddle blit clears plane 6 under the paddle, ball image stored 2 columns left in its
  word (shadow edge fits).
- Frame loop (v2): draw first at line 245, then input + logic, then `update_copper` (+1 frame input latency).
  **Double copper list:** `cop[2][360]`, slot pointers into list 0 + `cop_d` (`CSLOT`), palette key and enemy /
  bonus / shot sprite buffers per list; written in the logic phase, COP1LC → shown from the next vertical blank.
- Drawing optimised (no core change): blitter common registers once per object, `BWAIT` / `Y40` macros (`hw.h`), no
  vbcc multiplications / indexed loops in the drawing, sprite pictures copied only when they change, HUD at most one
  field per frame.
- **Memory map:** every fixed address in `port/amiga/game/memmap.h`, checked by `port/tools/amiga/check_memmap.py`
  from `amiga.sh` (writes `build/work/amiga*/memmap.txt` with the free gaps).
- Test builds (opt-in; `make amiga` / the release ADF contain none of it, the two-ball bonus works as before):
  - `BENCH=1 port/scripts/amiga.sh` → `crack_bench.adf`; `port/scripts/vamiga.sh` (pinned vAmiga `6691bdd`) +
    `port/tools/amiga/bench/vbench.cpp`: beam stamps per section, micro benchmark, snapshots.
  - `TWOBALL=1` → `crack_twoball.adf`: normal game, a second ball whenever one flies (`force_two`).
  - `BALL3=1` with `BENCH=1` or `TWOBALL=1` → `*_ball3.adf`: a draw-only dummy third ball.
- `docs/GAMEPLAY_IMPROVEMENTS.md`: item 4 (ball shadow) done, item 40 (smooth display on host apps) added.

### Results (bench, 20,000 frames, beam stamps; drawing in raster lines, limit 112)
| | median | 95 % | 99 % | over 112 |
|---|---|---|---|---|
| before the optimisation (one ball) | 112 | – | – | ~40–99 % |
| one ball | 71 | 82 | 109 | 0.95 % |
| two balls (frames with both drawn) | 72 | 83 | 123 | 1.6 % |
| three balls (dummy, frames with all drawn) | 90 | 101 | 152 | 2.6 % |

Per ball ≈ 18 lines (put back 4.5, save + shadow 9.0, ball 4.4). Whole frame (two balls): median 169, 6 frames of
18,347 over 313. René in vAmiga with three balls (2026-12-10): POINTS max 141–152 / 268, no visible problem.

## Done: power tower fades with the screen (`feature/tower-fade`, 2026-12-10; checked by René in vAmiga)
- While fading, the tower keeps its band colours, faded like the palette (was: colour 5 of the picture, green).
  `cg_render.c` (`fade_col`), Amiga `game.c` (`tower_fade`). `docs/GAMEPLAY_IMPROVEMENTS.md` item 41.

## Done: `make amiga-bench` (`feature/amiga-bench`, 2026-12-10)
- `port/scripts/amiga_bench.sh`: BENCH disk → vbench → `port/tools/amiga/bench/report.py` (drawing per number of
  balls, sections, whole frame). Comparison: `BASE=<git ref>` (built in a worktree, `.buildtools/` shared) or
  `BASE=<file.adf>`, both runs at once, side by side with the difference. `BALL3=1`, `FRAMES=`, `SNAP=`, `KICK=`.
- `game.c` BENCH publishes the balls drawn per frame at $1F0; vbench writes it into `sections.csv`.
- `make setup` builds the vAmiga core + vbench outside CI (`CI` unset). Docs: `docs/BUILD.md` "Amiga frame bench",
  `docs/C_CORE.md` (Tests), CLAUDE.md "Amiga frame budget".

## Done: game screen polish (`feature/game-screen-polish`, 2026-12-10)
- Bricks without the black line between them (colour 0 in column 0 of every Back-sheet tile, copied by `DrawBlock`);
  left bamboo 1 pixel left with a single black gap, picture from x 32 (the original's CopyPic blanked x 33, 34); life
  icons with a 2-pixel drop shadow, at x 191 − 17 n, y 191; brick and paddle shadows 2 / 2 (C core and Amiga; Amiga
  bricks section faster); softer brick bevel (edges colour 2 `$DDD` / 7 `$777` instead of 1 / 6);
  "GAME PAUSED" in white (colour 1, not cycled) with a 1-pixel drop shadow; picture up to the top bamboo (1-pixel gap); ball shaded in the fixed colours 0..7 (outline idea: item 47); side drops removed, bamboos closed
  (open: the door bonus has no visual cue now, `docs/GAMEPLAY_IMPROVEMENTS.md` item 46). Data from the generator (`make_game.py` → `bricks.json`, `lives.json`,
  `BackPic1-8_index_v2.png`, `frame_index_v2.png` from the artwork `art/game_pic1..8.png`, `art/game_frame.png`); HTML reference unchanged. Details: `docs/GAMEPLAY_IMPROVEMENTS.md` item 45.

## Done: coconut game removed (`feature/remove-coconut`, 2026-12-10)
- Gone from v2 everywhere: core (`cg_coconut*` deleted, game / menu / flow without it), desktop, web, iOS, Amiga
  (`coconut.c`, bonus screen, disk block). Menu picture without the switch (`custom/gfx/MenuGfx.png`). The HTML
  reference keeps the original's coconut game. Details: `docs/GAMEPLAY_IMPROVEMENTS.md` item 44.
- Built-in asset ids changed (embed.py / web `wa_file`): WAVs 22..29, music 30.

## Done: menu 320 x 200 (`feature/menu-200`, 2026-12-10)
- The menu shows the top 200 of its 256 rows on all platforms (better ratio on iOS, same size as game / hall of
  fame). Wipe 50 frames, test area bottom right (x >= 288, y >= 184). `docs/GAMEPLAY_IMPROVEMENTS.md` item 42.
- Stage letter in the menu font (cut once from the menu picture, H built from two I stems), centred after "STAGE:",
  with shadow; no sprite any more. The letters: `art/menu_stage_letters.png` (hand-editable, `art/README.md`, the new
  folder for v2 artwork). `docs/GAMEPLAY_IMPROVEMENTS.md` item 43.
- vbench: `VBENCH_CLICK=f1,f2` clicks the left mouse button at those frames (the normal disk into the menu).
- Screen sizes now: intro 1 356 × 284, intro 2 320 × 230, menu / game / hall of fame 320 × 200, coconut game 320 × 256.

## Next tasks
1. Next v2 feature (René decides; candidates below and in `docs/GAMEPLAY_IMPROVEMENTS.md`). For any drawing change on
   the Amiga: `make amiga-bench BASE=HEAD` before committing.

## Later: drawing optimisation (when the falling bonus becomes a bob or more bobs come)
- Outlook: the falling bonus as a bob with shadow ≈ 22 lines → with three balls median ≈ 112, ≈ 73 % of frames over
  (estimate). Needs:
  - c. **Interleaved bitplanes:** 1 blit per object instead of 5–6 (a ball ≈ 5 lines instead of 18); copper modulos,
    the Amiga data converter (bob masks repeated per plane, ~10–15 KB), all CPU drawing; full-screen blits split
    (1024-row limit); plane 6 shares BPL2MOD with planes 2/4.
  - d. **Double buffering:** the drawing gets the whole frame (313 lines with the logic) instead of 112; bricks /
    holes / HUD into both screens; optionally a clean background screen (erase = copy from it, no save blits).
  - c and d are independent and combine well: one refactor in two measured steps (interleaved first). Memory: the
    game has 126 KB free at $4D6B4..$6C400 (second screen + background = 96,000 + masks fit; see `memmap.txt`).
- Cheaper levers: b. draw the bottom zone (paddles, drops, lives) after the top (−31 lines from the critical part);
  postpone HUD / brick updates by a frame when the drawing is late (cuts the 99 % tail).
- Tight: BSS 484 bytes free (copper lists / sprite buffers could move to fixed chip addresses), code 8.9 KB below
  $24000.
- Later on v2 (René): falling bonus → bob, enemies removed, two-ball bonus stays (bobs); item 40 (vsync /
  interpolation on host apps, after item 8 precise ball movement).

## Known issues / watchouts
- **Amiga raster budget:** one display buffer, 112 lines for all drawing; every new bob costs ~18 lines (≈ 1 line per
  blit setup). Level changes (disk loads) are expected outliers.
- Bench stamps cost ~1–2 lines (BENCH build only). In BENCH the POINTS field shows the time display (a 7-digit
  redraw every second).
- Sprites (enemy, laser shot, falling bonus) draw in front of the ball bobs.
- Two balls on the Amiga: one ball's shadow can darken the other ball if they overlap (the C core excludes both).
- Ball clipped at x 207: at most one pixel column at the right wall at top speed (the sprite used to overlap the frame).
- `port/amiga/test/profile_game.py` no longer links (non-static helper names collide across core files since
  2026-12-05) — fix separately.
- Desktop judder: 50 Hz timer without vsync on 60/120 Hz displays, worse when launched in the background (item 40).
- `ctool.sh` / `amiga.sh` rebuild `build/assets`; set `CRACK_TEST_BONUS` for every command of a test run, then rebuild
  without it.
- vAmiga keeps disk writes (hall of fame) in its own copy; quit vAmiga before opening another ADF.
- vAmiga core is GPL v3: test tool only, never shipped; `vbench` needs `Kickstarts/kick13.rom` (git-ignored, local
  only, not in CI).
