# Handoff (2027-01-01: slow-ball bonus PR open; start stage + enemies per level on `feature/level-bot`, local)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (release flow and earlier findings: `17e4e81`).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `775ed9d` (#134). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2` (squash merge). **No commit / push / PR without René's
  OK.** Before a push: the full check sequence of CLAUDE.md (**back up `build/work/play/` first: `make clean` deletes
  it**).
- **`feature/slow-ball`** (PR against `v2`, see `gh pr list`): bonus 18, the slow ball (a turtle): every ball at 70 %
  for 30 s (EASY 60 s), then back an eighth every 12 frames; another catch ends it the same way (not the extra life,
  nor the multi-balls), a lost life / the next level at once (`docs/BONUS_STATUS.md`, `docs/BALL_MODEL.md`). 10 bonus
  symbols: crack tiles from 23 (`CG_CRACK_TILE`), 53 coin pictures, `CG_PP_BAT` 10; `CG_SNAP_VERSION` 3. Test level
  `CRACK_TEST_LEVEL=slow`. René's play test: "feels good".
- **`feature/level-bot`** = `452ee56`, two commits on `775ed9d` (#134), **local only, not pushed, no PR** (ask René):
  level bot + `make level-report`, recordings (`REC=1`, `fit_player.py`, the window scale in the header), and (the
  second commit) the **start stage** `tools/assets/test_levels/stage_start.json` (16 levels, a test set over Stage A
  1..16: `CRACK_TEST_LEVEL=stage_start make desktop-run START=game`), the **enemies per level and difficulty** (a test
  entry with its own cast: `"enemies": {"NORMAL": [...], "HARD": [...]}`, `"first": 20`; `docs/ENEMIES_V2.md` 7.1),
  `level_report.py` drawing the test set's grids. Design of the stage: `TODO.md` "Levels" (René 2027-01-01: learn the
  play and stay in the game; level 1 no bonus, then one bonus brick per level, one new kind per level; grey from 5,
  brown from 8; enemies new only in 4, 11, 15).
- **René's recordings:** `_backup/play_2026-12-31/` (13 `.rec`, NORMAL, 2026-12-30 / 31 morning) + the fits of
  2027-01-01 (`human_fit_2027-01-01_std.txt` = the 20 games in the standard window, used for the stage; `_all` = all 25).
  **Lost:** the 12 recordings of 2026-12-31 23:16..23:51 (A22, A30, A32 ×2, A23 NORMAL; A32 ×2, A23, A1, A7, A11 ×2
  HARD): `make clean` of the pre-PR check deleted `build/work/play/` (no Time Machine snapshot; René may have a backup
  disk). Never into git (hall of fame).

## Key technical findings (verified, do not re-investigate)
- **`make clean` = `rm -rf build`:** René's recordings in `build/work/play/` go with it. Copy them to `_backup/` first.
- **The fit (`fit_player.py`) does not converge:** `late` runs to its lower limit (20 → 1..2) and `react` / `tail` push
  against each other; the same with and without the zoomed games. The bot loses fewer balls than René even without late
  correction: his losses come from something the bot does not model (likely HARD's faster balls). Fix the fit method
  before trusting `late`.
- **Level bot noise:** a level's median time moves ±10 s with its position (seeds and enemies go by the level number);
  tune with `SEEDS=30`. One failed run of 30 makes a level yellow. The laser shortens a level a lot (36 bricks: 60 → 47 s).
- **Brick geometry:** cells 16 × 8 from x 32 + 16 c, y 7 + 8 r (`BRICK_T`); the top wall at y 6 (`FIELD_T`). The ball
  is a 6 × 6 box; a ball "in" a brick on screen is a destroyed brick still fading (10 frames). Laser bolts 4 × 5.
- **Amiga sprite x:** with DIWSTRT `$81` a sprite shows at x = HSTART − 128; the renderers' 2 h − 129 = HSTART 2 h − 1.
- **Pixel checks:** render frames with `cg_render` (`CgRender.layer` / `.base`); headless:
  `CRACK_TEST_BONUS=all port/scripts/ctool.sh headless --run --seed 7 --script catch --frames 60 --out DIR/g`
  (`--screen howto --page 2` for the bonus page). Amiga: `make amiga-bench SNAP=f1,..` → `snap<f>.ppm`, screen pixel
  (x, y) = texel (372 + 4 x, 44 + y); delete the ppm files afterwards.
- **Counts derived, not written:** the bonus types (`CG_BONUS_LAST`), the tiles (`TILES` from `CG_CRACK_TILE`), the
  coin pictures (`cg_fall_pic`), the Amiga's glint range and data check: a new bonus type changes `bonus_sym.py`,
  `CG_BONUS_LAST`, `CG_CRACK_TILE`, `make_menu.py` / `cg_info.h` (`CG_PP_*`), `levels.py`.
- **Stale objects:** `cbuild_obj` rebuilds by mtime; after sed swaps within a second `rm -rf build/work/cobj
  build/work/cobj-asan build/work/ctools*`.
- **Demo:** neighbouring seeds play the same demo; the demo always plays `art/demo_level.json`.
- **Recordings replay exactly only with their own build** (header `"build"`); relative paths to `ctool.sh replay` fail.
- **Snapshot check (`cg_valid`):** every `CgGame` layout change exposed an unvalidated field or a hard-coded bound (bridge
  test `snapshot_edited`): add a `cg_valid` line for every new field.
- **68000:** `emu_compare.py --steps/--profile` for logic; `make amiga-bench` cannot compare logic changes. vbcc:
  `*2^n` = shift, signed `/2^n` = `__divs`, `*11` = mulu. Amiga stack high-water: game 668 of 2,560 bytes.
- `make lint`: one cppcheck note at `game.c:965` (shift of a negative value) is already on `v2`.
- Do not run two `make amiga-*` at once. zsh: no word-split of `$VAR` (use `${=VAR}`). Browser checks are René's.
- Code style (René): explicit comparisons (`c == 0`), no comma operator, readable steps over compact tricks.

## Exact next step
1. The slow-ball PR: watch CI, René merges. Then rebase `feature/level-bot` onto `origin/v2`, set the start stage's
   level 4 bonus to the slow ball (B18; level 4 repeats auto now, nothing new there) and run the bot
   (`CRACK_TEST_LEVEL=stage_start make level-report STAGES=A SEEDS=30 HUMAN="$(cat _backup/play_2026-12-31/human_fit_2027-01-01_std.txt)"`;
   the generator of the draft was in the scratchpad: edit the JSON directly).
2. René plays the start stage (NORMAL and HARD); then the menu slot for it and a PR for `feature/level-bot` (ask).
3. Open: the fit method (above); the recordings outside `build/` (proposal); `TODO.md` "Open".
