# Handoff (2026-12-24: #30 menu font, #31 laser, #32 docs, #33 HUD merged; sound volume on `feature/volume`)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in
`TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (the one before this covers
#21-#27 in detail), `git show 747de73:HANDOFF.md` (#15-#20), `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `5853280` (#33). New work: `feature/<name>`
  from `origin/v2`, one PR each, base `v2` (no stacked PRs). Handoff updates go through a PR too. No worktree; branches
  (2026-12-24): `main`, `v2` and `feature/volume` (uncommitted, no PR yet).
- **`feature/volume` (uncommitted):** `MASTER_GAIN` (`cg_mixer.c`) 0.2 -> 0.35 (-14 -> -9 dB) for desktop, iOS, web:
  René found 0.2 and 0.28 a bit too low on iPhone, iPad and macOS; 0.35 ok (compared with the music player, iPad +
  macOS). `make test` passes. Docs: `C_CORE.md` (mixer), `TODO.md`, this file.
- **#33 HUD (merged, squashed as `5853280`):** SCORE on top (line 46), LEVEL · R · place
  (`--` below the list), **NEXT** (was POINTS: points to the next place, line 138), HISCORE. `art/game_frame.png`:
  label blocks swapped (seams smoothed), new NEXT label drawn as sticks (wood 4 / 6, grey 7, black shadow; rune E),
  SCORE 1 px thicker, HISCORE shadow 3 -> 2 px, value fields' corners rounded. `cg_render.c hud_num` / Amiga
  `font_digits`: rows 1..8 only (keeps the corners); `draw_hud` positions swapped, place 0 -> `--` (both renderers).
  `original.sha256` updated; README `game.png` / `game2.png` renewed. Label scripts + previews:
  `_backup/hud_labels_2026-12-24/` (`swap.py`, `next_label.py`, `thicken.py`, `hiscore_shadow.py`, the frame before).
- **#30 menu font:** all 39 glyphs of `art/menu_font.png` redrawn upright by hand; the picture holds letter + 1-px
  outline only, `cg_menu_font_shadow` draws the shadow (letter + outline, 1 px right / down); kerning computed for even
  spacing (~3 px, 38 pairs, max 64); upright previous / next triangles; labels x 69 (`CG_MENU_LABEL_X`). Previews and
  scripts: `_backup/menu_font_hand_2026-12-24/`. Checked by René on desktop and Amiga.
- **#31 laser bonus:** paddle keeps its width; ends orange with a muzzle flash (`cg_laser_flash`, `gfx.bin` event kinds
  5 / 6); held button fires every 10 frames, up to 3 shots in flight (`CgShot shot[CG_SHOTS]`; Amiga: sprite 6 reused
  down the screen, `shot_list`); bolts 4 x 5 in cycling colour 31; shots hit the top row (dropped above v 50). Power
  +2 per shot; from 180 (`CG_LASER_WARM`, the tower's 7th lowest box) every second shot (`las_half`) and the gap grows
  10 .. 28 frames; at 230 (`CG_LASER_HOT`) no shot, the laser ends like an enlargement's time (boom, tower empty, power
  back to the catch's, `las_p0`). Multi-ball keeps the laser. Tools: key F (cheat), headless `--laser F`,
  `CRACK_TEST_LEVEL=laser` (`tools/assets/test_levels/`), `make amiga-bench LASER=1`, `profile_game.py --laser`.
- **#32:** laser docs; README screenshots rendered headless (`ctool.sh headless`, 2x; intro 640 x 230 -> 460).
- **Before (#21-#27):** see `git log -p -- HANDOFF.md`.
- **Last checks on #33** (2026-12-24): clean `make build && make test && make check-assets && make converted` pass
  (39 tests), `converted/` clean; `make amiga-bench BASE=HEAD`: "lives, HUD" 4.4 -> 4.4 (-0.1), drawing unchanged.
- **Checks on #31**: `make clean && make build && make test && make check-assets && make converted`
  pass (79,797 + 39 checks), `converted/` clean. Laser bench (final): drawing 3 balls 99 % 106.1 lines, max 132.7
  (0.03 % over 112); 231 of 18,626 frames lost (1.24 %; normal bench 0.9 %).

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
- **zsh:** an unmatched glob (`rm $DIR/*.png` on an empty folder) aborts the whole `&&` chain.
- Older findings (loading, emulator, blitter, audio, vplay recipes): `git show 0d29925:HANDOFF.md` and the previous
  form of this file.

## Not yet seen / confirmed by René
- Not yet: the new HUD on the Amiga (#33: `--`, the place box's rounded right corners after a place change, grey after
  a continue, T readout in NEXT); the laser on the Amiga and on iOS (a tap fires one shot, a held finger fires on; desktop played); three
  balls at the final 90 / 80 / 70 %; #24 gentle restart by hand; iOS menu button taps and on-screen Esc / pause; #20
  name entry typed in an app; Linux arm64 slowness; OS-free boot on a real Amiga.

## Exact next step
0. `feature/volume`: commit (volume + docs + this file) when René asks, run the pre-PR checks, push, PR to `v2`.
1. Ask René for his vAmiga check of #33 (list above); fixes on a new branch from `origin/v2`.
2. Then ask which item is next. Open candidates (`TODO.md`, Game): item 22 power tower warning (proposal in `TODO.md`;
   the laser no longer fills the tower: now the enemy touch on HARD only), keyboard play (cursor / WASD with acceleration), remember menu settings, the `brick_hit` / brick-redraw
   cost on HARD (`TODO.md` "Amiga frame time on HARD"); Amiga hall of fame save (raw MFM writer, `rawdisk.c`).
3. `git switch -c feature/<name> origin/v2`; show a proposal (preview picture for visual work) first, code after OK.
4. Before a PR: `make clean && make build && make test && make check-assets && make converted` (`converted/` clean);
   Amiga drawing changes: `make amiga-bench BASE=origin/v2`; logic changes: the logic line in `summary.txt`.
