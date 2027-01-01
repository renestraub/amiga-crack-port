# Handoff (2027-01-01 evening: the start stage as Stage F on `feature/level-bot`, PR to `v2`)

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
- **`feature/level-bot`** (5 commits on `b2985fc`, PR to `v2`; `0bf7830`: pause holds the paddle, laser
  temperature, wisp later, auto bonus 45 s steering, start stage levels 4, 5, 6, 10); the last commit: the start stage
  as **Stage F** (René 2027-01-01: the last stage, so A..E, settings and recordings stay; no HARD speed-up in F: it only
  acts from level 17):
  - `art/stages/stage_start.json` (moved from `test_levels/`, `"stage": "F"`) → `game/stages/Start.raw`: the new stage
    form of `levels.py` (no `"tail"`, 1..32 levels, `"enemies"` per difficulty / `"first"` / `"loop"`; 6144 bytes, `STG2`
    + level count at offset 6080); the converted F..O stay for the HTML reference.
  - Core: `CG_STAGES` 6, `cg_stage_levels` (end of game, level clamp, `cg_valid`); `foe_entry` matches stage << 8 |
    level (test levels Stage A = 0, F's entries always in `enemy.bin`). Asset id 22 `A_STAGE_F` (`STAGE_ASSET`, web
    `wa_file`), so the other ids stay; Amiga `stage5.pk`; emu tools slot 5; level bot / report up to the stage's levels.
  - Verified: `make build`, `make test` (new flow test `stage_f_the_start_stage`), `emu_compare.py` A / F (5 runs)
    identical; F renders frame for frame the same as the old test set (`headless`, 40 frames); level report F
    `SEEDS=30` all 30/30 (the bot's own randomness takes the stage letter, so its runs differ from the test set's);
    `make check-assets` (`original.sha256` updated: `enemy.bin`, `Start.raw`, manifest); `make lint` only the known two.
    No amiga-bench (no drawing change), not run on the Amiga by René yet.
- **Start stage** = Stage F (16 levels). Plan (René): stages of 16 levels; a new stage later (**wait**). Diode brick
  idea (**wait**). Level 16 comment: disregarded.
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
1. René plays Stage F (`make desktop-run START=game STAGE=F`, the menu's F, the Amiga `make amiga-run`) and reviews /
   merges the `feature/level-bot` PR (check it is OPEN before any further push).
2. After the merge: new work on `feature/<name>` from `origin/v2`.
3. Waiting on René: the next new stage, the diode brick. Open: the fit method, power tower colours, `TODO.md`.
