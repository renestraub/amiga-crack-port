# Handoff (2027-01-01 evening: start stage play-test fixes on `feature/level-bot`, uncommitted)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (release flow and earlier findings: `17e4e81`).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `775ed9d` (#134). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2` (squash merge). **No commit / push / PR without René's
  OK.** Before a push: the full check sequence of CLAUDE.md (**back up `build/work/play/` first: `make clean` deletes
  it**).
- **Slow ball** merged (#135, `origin/v2` = `b2985fc`).
- **`feature/level-bot`** = `b5e9ffb` (3 commits on `b2985fc`, **local only, no PR**; ask René) + **uncommitted** work
  of 2027-01-01 from René's play test (8 files; commit message draft: "Game: pause holds the paddle, laser temperature,
  wisp later, auto bonus 45 s steering; start stage levels 4, 5, 6, 10 (v2)"):
  - Pause bug (the "ball not on the paddle" TODO): in the pause the mouse moved the paddle, the waiting ball stayed and
    jumped after it. Now `cg_pointer` / `cg_pointer_rel` leave the paddle in the pause (absolute: `glide = 2` after it).
    Flow test `pause_holds_the_paddle`.
  - Laser temperature (`CG_LASER_SHOT` 14 a shot, −1 a frame, `CG_LASER_HOT` 250 ≈ 12.5 s nonstop, then `las_hot`
    until < `CG_LASER_COOL` 150 = 2 s); `las_half` renamed `las_hot`, a `cg_valid` line; EASY no heat.
  - Wisp helper (`enemies.json`): EASY / NORMAL ≤ 3 bricks, HARD ≤ 1, each 3000 frames.
  - Auto bonus: `AUTO_F` 45 s; steers with `demo_paddle` while the ball flies (no enlarge chase, `g->demo` check).
  - `stage_start.json` levels 4 (B18 row 7), 5 (B11 replaces bottom G2), 6 (G3 row 8 gone), 10 (B17 row 8).
  - Verified: `make build`, `make test` pass; `emu_compare.py` scripts 0 / 2 identical (3000 frames); level bot
    (`SEEDS=30`) MID 0:45 .. 2:17, all ≥ 25/30, level 16 25/30. `make lint`: only the known `game.c:965` and an old
    `replay.c:48` leak note. No amiga-bench (logic only).
- **Start stage** `tools/assets/test_levels/stage_start.json` (16 levels over Stage A 1..16; after 16 the **old** A17..32
  follow: René's "levels 22, 30, 31" were old ones). Plan (René): stages of 16 levels; these 16 = Stage A; a new Stage B
  later (**wait**). Diode brick idea (**wait**). Level 16 comment: disregarded.
- **René's recordings:** `_backup/play_2027-01-01/` (3 of 2027-01-01, the long one = all 32 levels, replays exactly
  only with build `b5e9ffb`: the pause fix changes it); `_backup/play_2026-12-31/` (13 `.rec`, NORMAL, 2026-12-30 / 31 morning) + the fits of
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
1. René reviews / plays the uncommitted changes (`CRACK_TEST_LEVEL=stage_start make desktop-run START=game`, pause
   with the ball waiting, laser, auto, wisp); on his OK commit on `feature/level-bot` (draft above).
2. Then the menu slot for the start stage as Stage A and a PR for `feature/level-bot` (ask; back up `build/work/play/`
   before the pre-push `make clean`).
3. Waiting on René: Stage B (16 new levels), the diode brick. Open: the fit method, power tower colours, `TODO.md`.
