# Handoff (2026-12-24: #30-#40 merged; last: #39 Linux AppImage, #40 web app on GitHub Pages)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in
`TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (the one before this covers
#21-#27 in detail), `git show 747de73:HANDOFF.md` (#15-#20), `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`, no more work there (René 2026-12-24); `v2` = improved, `origin/v2` =
  `d5345d6` (#40 GitHub Pages). New work: `feature/<name>` from `origin/v2`, one PR each, base `v2` (no stacked PRs).
  Handoff updates go through a PR too. **No PR (and no push for one) without René's OK.** Branches cleaned up
  2026-12-24: only `main` and `v2` left, locally and on GitHub (merged PR branches deleted, no agent worktrees).
- **Web app online (#40, merged, `d5345d6`):** **https://renestraub.github.io/amiga-crack-port/** (the root forwards
  to `app/`, query kept). `.github/workflows/pages.yml` builds on Linux and deploys `build/pages` (`make web-pages`:
  only the v2 app, not the HTML reference pages, René 2026-12-24) on every push to v2 that is not docs-only, and by
  hand (Actions -> Pages -> Run workflow). The app fetches `crack.wasm` and its data with `?v=<version>` (no stale
  cache mix). GitHub settings done by René: Pages source "GitHub Actions", environment `github-pages` allows `main`
  and `v2`. The first deploy failed with 404 (Pages enabled after the run started); a rerun of the failed job worked.
  Checked: the site and `crack.wasm` load (HTTP 200), version `1.0.0+142.gd5345d6`; René has not yet played it there.
- **Linux AppImage (#39, merged, `173450a`):** the release's Linux download is `crack-<v>-linux-<x86_64|arm64>.AppImage`
  instead of the tarball: `port/scripts/appimage.sh` (Linux only, CI) = the pinned AppImage runtime (type2-runtime
  `20251108`, sha256 in the script, cached in `.buildtools/appimage/`) + a zstd squashfs (`mksquashfs`) of an AppDir
  with the unchanged program, `crack.desktop` and `art/icon.png` (Herby's first intro frame ×4, made once by
  `tools/assets/make_icon.py`, now artwork). CI: `linux` builds it, `linux-test` runs it 10 s on Debian 12, Fedora,
  Ubuntu 24.04 (both architectures, `APPIMAGE_EXTRACT_AND_RUN=1`: no FUSE in containers): all pass. No Windows
  version (René 2026-12-24). First shipped by the next version tag; not yet run on a real Linux desktop.
- **#38 (merged, `e8d3bf0`):** the levels as JSON, the single source: `converted/stages/Stage_A..O.json`
  replace the `.raw` (written by `copy_data.py` from `amiga/data/Stages`), `art/demo_level.json` (`"stage": "demo"`),
  `tools/assets/test_levels/laser.json` (`"stage": "laser"`), all read by `tools/assets/levels.py` (one grid row per
  line; cells `.` `1`-`6` `X` `G<n>` `B<n>` `#hh`; `hits` and the 64-byte `tail` kept). Every built `.raw` is
  byte-identical (`original.sha256`: only `hiscore_data.json` changed, by its new `"version": 1`). Hall of fame JSON
  `{"version":1,"entries":[...]}` (desktop / iOS `hiscore_json.c`, web localStorage `crack.hiscore.v2` from JS); old
  forms not read (never released). Clean pre-PR checks passed (79,804 + 48); `make amiga-bench LASER=1` runs. René
  tried the web hall of fame (enter a name, reload): ok.
- **#35 (merged, `1f8e8f8`):** (1) the menu's name entry test
  area is the top left Herby (x 14..59, y 2..73, `CG_MENU_HITEST_X0..Y1` in `cg_menu.h`), the bottom right corner is
  gone; core, so every target incl. the Amiga mouse (Amiga key N stays); `flow_test.c` / `ios_bridge_test.c` tap
  (36, 40). (2) iOS `GameView.swift`: the menu froze after the stage picker was closed by a tap outside its box;
  `StagePicker` now swallows its touches, `closeStagePicker` / `clearTouch` reset the finger, the picker closes when
  the menu idles away. René checked both on the iPad Air (`DEVICE="iPad (4)"`): ok.
- **#36 settings (merged, `a3db4e3`):** the menu's settings (stage, difficulty,
  music, effects) persist. Core: `cg_flow_init(..., stored, settings)` (`CgSettings` or 0; must be in init: `--start
  game` makes the game there), `cg_flow_take_settings` (once, 25 frames after the last change or when the menu ends).
  Desktop / iOS `settings.json` next to `hiscore.json` (`port/host/settings_json.c`, bridge `crack_take_settings`),
  web localStorage `crack.settings.v1` (JSON from JS, `wa_take_settings` packed). `--stage` / `--difficulty` / `?stage=`
  win; `--resethi` keeps the settings. Clean pre-PR checks passed (79,804 + 43); René tried macOS, iPad and web: ok.
  `test_wasm.py` not run (no `wasmtime` in the venv).
- **#34 volume (merged):** `MASTER_GAIN` 0.2 -> 0.35 (-9 dB), desktop / iOS / web.
- **#33 HUD (merged, squashed as `5853280`):** SCORE on top (line 46), LEVEL · R · place
  (`--` below the list), **NEXT** (was POINTS: points to the next place, line 138), HISCORE. `art/game_frame.png`:
  label blocks swapped (seams smoothed), new NEXT label drawn as sticks (wood 4 / 6, grey 7, black shadow; rune E),
  SCORE 1 px thicker, HISCORE shadow 3 -> 2 px, value fields' corners rounded. `cg_render.c hud_num` / Amiga
  `font_digits`: rows 1..8 only (keeps the corners); `draw_hud` positions swapped, place 0 -> `--` (both renderers).
  `original.sha256` updated; README `game.png` / `game2.png` renewed. Label scripts + previews:
  `_backup/hud_labels_2026-12-24/` (`swap.py`, `next_label.py`, `thicken.py`, `hiscore_shadow.py`, the frame before).
- **#30 menu font, #31 laser, #32 docs:** see the PR descriptions and the previous form of this file.
- **Before (#21-#27):** see `git log -p -- HANDOFF.md`.
- **Last checks on #33** (2026-12-24): clean `make build && make test && make check-assets && make converted` pass
  (39 tests), `converted/` clean; `make amiga-bench BASE=HEAD`: "lives, HUD" 4.4 -> 4.4 (-0.1), drawing unchanged.
- **Laser bench (#31, final):** drawing 3 balls 99 % 106.1 lines, max 132.7 (0.03 % over 112); 1.24 % frames lost.

## Key technical findings (verified, do not re-investigate)
- **Stale objects:** `cbuild_obj` (`port/scripts/cbuild.sh`) recompiles when the source is newer by `-nt`, which
  compares whole seconds: a source changed in the same second as its compile keeps the old object (desktop, tests).
  After a quick revert-and-restore, `sleep 1; touch` the file. Check with `stat -f '%Fm'` source vs `build/work/cobj/*.o`.
- **Laser shot positions:** from v 226 a shot passes 58 (row 1) and 52 (row 0, rows are `(v - 50) >> 3`); bolt
  columns `(h - 73) >> 3`, `(h - 81) >> 3`; field x 32..207, 11 columns of 16. Sprite 6 can only use colours 29 / 30 /
  31; 29 / 30 belong to every level picture, 31 is the copper-cycled colour (HUD digits, coins' ring, frame pixels).
- **Power tower:** 25 bands (`pw_col`, `ORG`), power / 10 = bands grey from the top; the paddle blows up past 240;
  power only falls by a bonus catch (halves) or the level change. Bands move in steps of 2 power per frame.
- **Amiga logic time** is the limit with three balls, not the drawing: slow frames are brick redraws of several hits at
  once (`draw_cell`, `restore`, `brick_cell`, `clear6`) and `brick_hit` incl. the row clear (~5,500 cycles).
- **Timing colours cannot measure the logic** (it often ends in the vertical blank); use the bench's logic line.
- **vbcc:** a 176-cell loop with an index costs ~7,000 cycles; use pointers; no runtime division (shifts: the gap's
  3 / 8 is `(d + (d << 1)) >> 3`).
- **Menu font:** cell 22 x 13, letter rows 1..10; the old baked shadow was the letter moved 2 / 2 (gaps on curves);
  the outline-only picture must leave the last row and column of each cell free (`make_menu.py` checks).
- **HUD layout:** fields are 7 font cells (8 px), `hud_num` base = byte offset of the last cell (score 1876 = line 46,
  points 5556 = line 138, hi 7396, place 3717 = x 288..303 line 92); boxes x ~233..302, the place box's right corners
  (x 303) lie inside its last cell. Glyphs 0-9 and '-' use font rows 1..7 only. Frame stone colours: 1 2 3 7 17 18;
  4 / 6 = label wood; 19 = ball, 31 = copper cycling (never pick them for art edits). `art/game_frame.png` also feeds
  the ORIGINAL build (`frame_index_v2.png`, `gfx.bin`), so art changes need `--update-original`.
- **Pre-PR checks** include `make converted` + `git status converted/` clean. **original.sha256** covers v2 assets too
  (menu, `gfx.bin`, `magnet.json`): `port/scripts/check_assets.sh --update-original` on intended changes.
- **Push only to an open PR:** `gh pr view <n> --json state` as its own step; René merges without saying so (#27, #31).
- **Build env:** `CRACK_TEST_BONUS` / `CRACK_TEST_LEVEL` must be set for every build command of a run (any build without
  them remakes the normal assets). The Kickstart ROM is only in the main checkout (`KICK=` from a worktree).
- **iOS touches:** a plain UIView subview passes unhandled touches up to `GameView`; if that view is removed while a
  touch is live, its end / cancel never arrives and `touch` stays set (`touchesBegan` takes a finger only while nil):
  overlays must swallow their touches. Device deploy: `make ios-run DEVICE="iPad (4)" START=menu` (iPad Air 5).
- **zsh:** an unmatched glob (`rm $DIR/*.png` on an empty folder) aborts the whole `&&` chain.
- Older findings (loading, emulator, blitter, audio, vplay recipes): `git show 0d29925:HANDOFF.md` and the previous
  form of this file.

## Not yet seen / confirmed by René
- Not yet: the laser on the Amiga and on iOS (a tap fires one shot, a held finger fires on; desktop played); three
  balls at the final 90 / 80 / 70 %; #24 gentle restart by hand; Linux arm64 slowness; OS-free boot on a real Amiga;
  the web app played from github.io (desktop browser, phone); the AppImage on a real Linux desktop (icon, menu entry).

## Exact next step
1. Ask René which item is next. Open candidates (`TODO.md`, Game): item 22 power tower warning (proposal in `TODO.md`;
   the laser no longer fills the tower: now the enemy touch on HARD only), keyboard play (cursor / WASD with acceleration), the `brick_hit` / brick-redraw
   cost on HARD (`TODO.md` "Amiga frame time on HARD"); Amiga hall of fame save (raw MFM writer, `rawdisk.c`).
2. `git switch -c feature/<name> origin/v2`; show a proposal (preview picture for visual work) first, code after OK.
3. Before a PR: `make clean && make build && make test && make check-assets && make converted` (`converted/` clean);
   Amiga drawing changes: `make amiga-bench BASE=origin/v2`; logic changes: the logic line in `summary.txt`.
