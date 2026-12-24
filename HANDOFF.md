# Handoff (2026-12-24: #30-#46 merged; last: #46 power tower only for the timed bonuses, THREEBALL test disk)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in
`TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (the one before this covers
#33-#44 in detail, the one before that #21-#27), `git show 747de73:HANDOFF.md` (#15-#20), `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`, no more work there; `v2` = improved, `origin/v2` = `bf66a1d` (#46). New
  work: `feature/<name>` from `origin/v2`, one PR each, base `v2` (no stacked PRs). Handoff updates go through a PR
  too. **No PR (and no push for one) without René's OK.** Local branches left: `main`, `v2`, this handoff branch.
- **#46 power tower = timed bonuses only (merged, `bf66a1d`; René played HARD: enemy on the paddle, laser overheating,
  ok):** item 22 (warning) done differently (René 2026-12-24). No power death (`die()` past 240 gone), an enemy on the
  paddle does nothing (was +30, bonus cleared, plopp; the ball-enemy hit `check_coll` stays), no halving on a catch,
  `power_soll` / `las_p0` / `pw_cnt2` / `TAB2` removed. In play `power` = 0; only `CG_PDOWN` fills the tower (every
  cleared level: 116 frames, 1,160 points). Laser on NORMAL / HARD: `laser_on()` starts a 60 s timer `las_n` / `las_f`
  (as `big_n` / `door_n`: clock in the last 8 s, gong, ducking); heat `las_heat` internal (+2 per shot, from 180
  every second shot, gap 10..28 frames, at 230 fires on at 28). EASY: no timers, no heat, tower full. Demo ends after
  `DEMO_T` = 6000 frames (by_lives = 1, as by itself), a key or a cleared level. Amiga drawing unchanged;
  `bench_laser` keeps `las_heat` 0 (nonstop fire). `flow_test`: `laser_fires_several_shots` (heat, timer, EASY),
  new `enemy_on_paddle_does_nothing`, demo 120 s; 79,829 + 52 checks. Clean pre-PR checks passed.
  Bench `LASER=1` vs `origin/v2`: drawing same, whole frame over 313: 0.86 % (base 0.94 %).
- **THREEBALL (#46):** the three-ball test disk is `THREEBALL=1` (`build/amiga/crack_threeball.adf`, define
  `THREEBALL` in `game.c`); `TWOBALL=1` does nothing now. The original's `twoball` (game.s, HTML) stays.
- **#44 keyboard play (merged):** ← / → and A / D move the paddle (`cg_keys` / `key_paddle`), ↑ / W = button; test keys
  only in cheat mode; lose a life = B. `key_paddle` only called while a key is held or the paddle moves (+0.2 lines).
- **#43 iOS Fire Laser zone, #42 auto launch 15 s (`WAIT_AUTO` 750), #40 web app on GitHub Pages
  (https://renestraub.github.io/amiga-crack-port/, `pages.yml`, `make web-pages`), #39 Linux AppImage
  (`port/scripts/appimage.sh`, CI only), #38 levels as JSON (`tools/assets/levels.py`), #36 settings persist, #35 name
  entry test area = top left Herby, #33 HUD (SCORE top, NEXT):** merged; details in the PR descriptions and the
  previous form of this file.
- **Laser bench (#31, final; #46):** drawing 3 balls 99 % ~106 lines, max 132.7 (0.04 % over 112); 0.86 % frames lost.

## Key technical findings (verified, do not re-investigate)
- **Power tower:** 25 bands (`pw_col`, `ORG`; Amiga `tower_values` copies 1..24 into the copper every frame, so tower
  colour changes cost no drawing). Shows the door's time first (catching the door ends enlarge / laser, so it is always
  the oldest), else enlarge, else laser (catching one ends the other), else full. `warn_left` follows the same order.
- **Stale objects:** `cbuild_obj` (`port/scripts/cbuild.sh`) compares whole seconds (`-nt`): a source changed in the
  same second as its compile keeps the old object. After a quick revert-and-restore, `sleep 1; touch` the file.
- **Laser shot positions:** from v 226 a shot passes 58 (row 1) and 52 (row 0, rows `(v - 50) >> 3`); bolt columns
  `(h - 73) >> 3`, `(h - 81) >> 3`. Sprite 6 can only use colours 29 / 30 / 31.
- **Amiga logic time** is the limit with three balls, not the drawing: slow frames are brick redraws of several hits at
  once (`draw_cell`, `restore`, `brick_cell`, `clear6`) and `brick_hit` incl. the row clear (~5,500 cycles).
- **Timing colours cannot measure the logic** (it often ends in the vertical blank); use the bench's logic line.
- **vbcc:** a 176-cell loop with an index costs ~7,000 cycles; use pointers; no runtime division. A plain call of a
  small static function every frame cost +1.4 lines: guard such calls in `cg_step`. To tell a real cost from a
  changed game path, compare `sections.csv` `balls` per frame, then the logic over the shared frames only.
- **Menu font / HUD layout:** see the previous form of this file (cells, `hud_num` offsets, frame stone colours
  1 2 3 7 17 18, never 19 / 31 for art). `art/game_frame.png` also feeds the ORIGINAL build: `--update-original`.
- **Pre-PR checks** include `make converted` + `git status converted/` clean; `original.sha256` covers v2 assets too.
- **Push only to an open PR:** `gh pr view <n> --json state` as its own step; René merges without saying so (#46 was
  merged within minutes).
- **Build env:** `CRACK_TEST_BONUS` / `CRACK_TEST_LEVEL` must be set for every build command of a run. The Kickstart
  ROM is only in the main checkout (`KICK=` from a worktree).
- **Worktrees:** `git worktree add ../amiga-crack-port-<x> -b feature/<x> origin/v2`, symlink `.buildtools` and
  `port/ios/Local.xcconfig` (`.buildtools` in `.git/info/exclude`).
- **Squash merges:** `git branch -d` refuses a merged branch; check `git diff <branch tip> <merge commit>` is empty,
  then `-D`. **Split commits** of a file with two changes: stage a filtered copy (`git hash-object -w` +
  `git update-index --cacheinfo`), no interactive add.
- **iOS touches:** overlays must swallow their touches (a removed view's touch end never arrives). Device deploy:
  `make ios-run DEVICE="iPad (4)" START=menu`.
- **zsh:** an unmatched glob aborts the whole `&&` chain.

## Not yet seen / confirmed by René
- The 15 s auto launch (#42) played; three balls at the final 90 / 80 / 70 %; #24 gentle restart by hand; Linux arm64
  slowness; OS-free boot on a real Amiga; the AppImage on a real Linux desktop; #46 on EASY / NORMAL (laser timer,
  full tower) and the demo's 120 s end.

## Exact next step
1. René picks the next v2 item (`TODO.md`, Game): enemies (item 5: to be removed, René 2026-12-24 "maybe completely";
   they now only turn a ball, on HARD), the `brick_hit` / brick-redraw cost on HARD ("Amiga frame time on HARD"),
   the Amiga hall of fame save (raw MFM writer, `rawdisk.c`).
2. `git switch -c feature/<name> origin/v2`; show a proposal (preview picture for visual work) first, code after OK.
3. Before a PR: `make clean && make build && make test && make check-assets && make converted` (`converted/` clean);
   Amiga drawing changes: `make amiga-bench BASE=origin/v2`; logic changes: the logic line in `summary.txt`.
