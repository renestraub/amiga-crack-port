# Handoff (2027-01-02: #140..#145 merged; `origin/v2` = `7bac84a`; the PR of `feature/amiga-interleaved` open)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (release flow and earlier findings: `17e4e81`;
the level bot / Stage F details: the form before this one).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `7bac84a` (#145). Checked out:
  **`feature/amiga-interleaved`** (from `origin/v2`), committed, PR to `v2`: interleaved screen, blitter nasty off in
  the game, `BlitRegs`, `load_level` faster, logic parts in the bench, `vbench.cpp` stamp fix, docs. Result: drawing with
  three balls 74.9 -> 54.1 lines, lost frames 36 -> 9 / 141 -> 28 / 234 -> 72 (`docs/AMIGA_FRAME_BUDGET.md` "Interleaved
  screen: built"). Passed: `make test`, `make lint`, `make check-assets`, `make amiga-loadtest`, `make amiga-faulttest`,
  0 warnings, picture comparison (25 of ~105,000 screens differ: glint / fading
  bricks). Full check from a clean
  state passed. **Not yet:** René has not played it. New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2` (squash merge). **No commit / push / PR without René's
  OK.** Before a push: the full check sequence of CLAUDE.md (**back up `build/work/play/` first: `make clean` deletes
  it**), **no compiler warning** (local log and the PR's CI log: `gh run view <id> --log | grep warning:`) and
  **`make lint` clean** (cppcheck 0 findings; read `build/work/lint/cppcheck.txt`).
- **Merged today:** #135 slow ball, #136 level bot + Stage F (the start stage, 16 levels), #137 power tower dimmed
  bands, **#138 laser heat**, **#139 no warnings**, **#140 Stage F tuning**, **#141 desktop window 4x**, **#142 lint
  clean**.
- **#142 lint clean** (`63d93f7`): `game.c` `ball_box` counts the cell row from `r1 = (l + 8) >> 3` (0..16, was
  `r = l >> 3` = -1 above the bricks: cppcheck `shiftNegativeLHS`), same cell and checks; `replay.c` selftest closes
  its file when `cg_flow_init` fails (cppcheck `resourceLeak`, since #136). Bench vs HEAD unchanged (drawing average
  82.7 / 82.7, `DEMO=1` 50.0 / 50.0, stack 632 / 632). `make lint`: all four tools 0. CI of #142: 0 warnings.
- **#141 desktop window** (René ran it: "works"): `port/desktop/main.c` `window_scale()`: opens at 4x (1280 x 800
  points, was 3x) or the biggest whole scale that fits `SDL_GetDisplayUsableBounds(0)` + `TITLE_BAR` 40; unknown: 3x.
  A bigger window = more mouse counts per game pixel (finer paddle); the recording header already stores the scale.
  `docs/C_CORE.md` updated. Full check passed, no warnings.
- **#138 laser heat**: 0..255, full rate (5/s) 10 s, then slower to 1 shot every 1.5 s, cools in 10 s; EASY no heat;
  nothing draws it (constants `CG_LASER_*` in the core; details: the PR).
- **#139:** `cg_enemy_ok`'s `IN(0, n)` / `IN(o, 0)` → `FITS(n)` / `INSIDE(o)` (GCC `-Wtype-limits`, in every Linux CI
  log since #102); `-Werror` in `cbuild.sh`, `desktop.sh` (About panel), `build_web.py`, iOS
  `GCC_TREAT_WARNINGS_AS_ERRORS`; `test.sh` had it. CI of #139: 0 `warning:` lines.
- **#140 merged** (`68d59cc`): F6 top row +
  checkerboard edge holes grey (G3); F13 a 5th brick row, X wall one row down, door bonus B15 in row 2's middle (the
  gate still ends most runs: René "ok for the first stage"); `web.sh` game inputs + `art/stages/*.json`;
  `original.sha256` (`Start.raw`); `docs/LEVELS.md` "Design rules for the stages" (moved from TODO). Full check
  passed, no warnings. René: Stage F play times "good enough, keep as is".
- **TODO.md cleaned** (backup `_backup/TODO_before_cleanup_2027-01-01.md`). Closed tonight (René): window size
  counts (#141), the AI-stage idea (the way new levels are made), the wisp's pull per level (obsolete: the helper is
  a late magnet now; `"helper": false` per level only if a new level needs it), A31 (a misunderstanding).
- **Start stage** = Stage F (16 levels; later the new Stage A). Plan (René): stages of 16 levels; a new stage later (**wait**). Diode brick
  idea (**wait**). Stage F not yet played on the Amiga.
- **René's recordings:** `_backup/play_2027-01-02_preinterleaved/` (the same 3), `_backup/play_2027-01-01/` (3, also in `_backup/play_2027-01-01_preballfree/` and `_preballbox/`, = `build/work/play/` now; the same 3 again in `_backup/play_2027-01-01_prelint/`, the #142 full check), `_backup/play_2026-12-31/` (13 +
  the fits). Lost: 12 of 2026-12-31 evening (`make clean`). Never into git (hall of fame).

## Key technical findings (verified, do not re-investigate)
- **`make clean` = `rm -rf build`:** René's recordings in `build/work/play/` go with it. Copy them to `_backup/` first.
- **Warnings:** the Mac's clang does not report GCC's `-Wtype-limits` (not even with
  `-Wtautological-unsigned-zero-compare`); no GCC / Docker on the Mac: the Linux CI job is the only GCC check. PRs get
  the Linux jobs only; macOS / iOS CI runs on pushes to `main` / `v2` that change a script or the workflow, tags, by hand.
- **The fit (`fit_player.py`) does not converge:** `late` runs to its lower limit and `react` / `tail` push against
  each other. The bot loses fewer balls than René (likely HARD's faster balls). Fix the fit before trusting `late`.
- **Start stage edits** (`art/stages/stage_start.json`): `levels.py --check` the file; `make level-report STAGES=F`
  (~7 s); `make check-assets` then fails on `Start.raw` by design: `check_assets.sh --update-original`, commit
  `tools/assets/original.sha256`.
- **Level bot, door:** a gate exit counts as cleared, so a level with B15 reachable early looks short (F13); the
  `door` column of `summary.csv` counts all three players' runs (up to 23); per player: `levels.csv` (`bot`, `result`).
- **Level bot noise:** a level's median time moves ±10 s with its position; tune with `SEEDS=30`. Its player
  randomness seeds with the stage letter: compare stages with `headless` (fixed script) and `cmp` the frames.
- **Brick geometry:** cells 16 × 8 from x 32 + 16 c, y 7 + 8 r (`BRICK_T`); the top wall at y 6. Ball 6 × 6 box;
  laser bolts 4 × 5, a shot flies 6 px a frame, 30 frames from v 226.
- **Amiga sprite x:** with DIWSTRT `$81` a sprite shows at x = HSTART − 128; the renderers' 2 h − 129 = HSTART 2 h − 1.
- **Pixel checks:** `cg_render` (`CgRender.layer` / `.base`); headless:
  `CRACK_TEST_BONUS=all port/scripts/ctool.sh headless --run --seed 7 --script catch --frames 60 --out DIR/g`.
  Amiga: `make amiga-bench SNAP=f1,..` → `snap<f>.ppm`, pixel (x, y) = texel (372 + 4 x, 44 + y); delete the ppm after.
- **Counts derived, not written:** a new bonus type changes `bonus_sym.py`, `CG_BONUS_LAST`, `CG_CRACK_TILE`,
  `make_menu.py` / `cg_info.h` (`CG_PP_*`), `levels.py`.
- **Asset ids:** new files at the end (`A_STAGE_F` = 22), so the other ids stay.
- **Stale objects:** `cbuild_obj` rebuilds by mtime; after sed swaps within a second `rm -rf build/work/cobj
  build/work/cobj-asan build/work/ctools*`.
- **Recordings replay exactly only with their own build** (header `"build"`); relative paths to `ctool.sh replay` fail.
- **Snapshot check (`cg_valid`):** add a `cg_valid` line for every new `CgGame` field (bridge test `snapshot_edited`).
- **68000:** `emu_compare.py --steps/--profile` for logic; `make amiga-bench` cannot compare logic. vbcc: `*2^n` =
  shift, signed `/2^n` = `__divs`, `*11` = mulu. Amiga stack high-water: 1,012 of 2,560 bytes.
- **`make lint`** fails on any cppcheck finding (error, warning, portability), but the summary only says `lint: N
  reports`; the findings are in `build/work/lint/cppcheck.txt`. Clean on `v2` since #142.
- Do not run two `make amiga-*` at once. zsh: no word-split of `$VAR` (use `${=VAR}`). Browser checks are René's.
- Code style (René): explicit comparisons (`c == 0`), no comma operator, readable steps over compact tricks.

## Exact next step
1. René plays `build/amiga/crack.adf` (`make amiga-run`). To look at: level start / change, the door, losing a life,
   rubble, the pause box, glints / hit flashes / fading bricks, the explosion, the magnet paddle.
2. The PR of `feature/amiga-interleaved`: read its CI log for `warning:`; René merges after playing. Then new work on
   `feature/<name>` from `origin/v2`; delete the merged branch.
3. Open (René decides): Stage F on the Amiga (pick F); the rework of Stages A..E per `docs/LEVELS.md` rules (`TODO.md`
   "Levels"); the new stage of 16 levels and the diode brick (both **wait**); the fit method (`fit_player.py`).
