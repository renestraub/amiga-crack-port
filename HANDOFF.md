# Handoff (2026-12-30: #115..#117 merged; level bot on `feature/level-bot`, René's recordings in; next: fit the player model)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (release flow and earlier findings: `17e4e81`).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `ca0c241` (#117). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2` (squash merge). **No commit / push / PR without René's
  OK.** Before a push: the full check sequence of CLAUDE.md. A merged PR's branch gets a new branch.
- **Merged 2026-12-29/30:** #113 handoff; #114 hall of fame score cap (L25); #115 v2 plays only stages A..E (F..O
  were one template, checked against all ADFs); #116 the wisp's pull leaves a ball alone whose path hits a breakable
  brick (`path_brick`); #117 the wisp as a late helper on EASY / NORMAL (≤ 5 breakable bricks, then 10 s;
  `enemies.json` `"helper"`, block tag FOE2; René played it: works).
- **`feature/level-bot`** = `f0d8d12`, one commit on `ca0c241`, **local only, not pushed, no PR yet** (ask René
  first). Contents: level bot + `make level-report` (`docs/LEVELS.md`), input-only recordings (`--record` /
  `--replay`, desktop `REC=1`), `replay.c`, `port/tools/levels/fit_player.py` + `make fit-player` (replays each
  recording with the build named in its header: worktree `build/work/replay/<hash>`, cached). Verified after the
  rebase: `make desktop-build` and `make test` (83,856 flow and 983 bridge checks, sanitizers clean, disksave) pass.
  This file's update is uncommitted on that branch.
- **René's recordings (2026-12-30, NORMAL, build `f0d8d12`):** `build/work/play/2026-12-30_*_A01|A02|A05|A07|A22_normal.rec`.
  Keep them out of git (they hold his hall of fame); copy them aside before any `make clean`.

## Key technical findings (verified, do not re-investigate)
- **Recordings replay exactly only with their own build** (header `"build"` = version.sh text,
  `X+N.gHASH[.dirty]`); `fit_player.py` `build_commit` / `replay_tool` handle it. Relative paths to `ctool.sh replay`
  fail (it cds into `port/`): use absolute ones.
- **Snapshot check (`cg_valid`) and layout changes:** the iOS bridge test `snapshot_edited` writes random bytes into a
  save under UBSan; every `CgGame` layout change so far exposed an unvalidated field (grey hits, timed-bonus steps,
  the brick box `bb_*`). Add a `cg_valid` line for every new field.
- **68000 cost of enemy logic:** `emu_compare.py --steps/--profile`; the helper's worst frame was 201,572 cycles (over
  one frame = 141,800) before the brick-box pointer walks; now 111,580. Inserting a path in `enemies.json` mid-list
  shifts path indices (tests): append new paths at the end.
- A stale `build/assets` (old enemy block) makes debug traces find nothing: rebuild the assets.
- **`__divs`** has a `divu.w` fast path (~270 cycles); per-frame code with known ranges: `cg_divu16`. vbcc: `*2^n`
  = shift, signed `/2^n` = `__divs` (keep `>>`), `*11` = mulu; no `bool`. `make amiga-bench` cannot compare logic
  changes (another build plays another game).
- Amiga stack ($600..$1000) high-water: game 816, `STACK=1` 1,008 of 2,560 bytes (2026-12-29).
- Do not run two `make amiga-*` at once. zsh: no word-split of `$VAR`, unmatched globs fail. Headless Chrome does not
  load pages in the agent's environment: browser checks are René's.
- Code style (René): explicit comparisons (`c == 0`), no comma operator, readable steps over compact tricks.

## Exact next step
1. `make fit-player` on René's 5 recordings (`port/tools/levels/fit_player.py`; output `build/work/play/human.txt`,
   `report.txt`), show René the fitted player (reaction, speed, offset spread) and the per-level times (A1 should be
   < 1 min for a normal player; A2 = the limit for easy levels).
2. `make level-report HUMAN="$(cat build/work/play/human.txt)"` and compare with `docs/LEVELS.md`'s first results.
3. Then the Stage A redesign (plan agreed: bands, static checks, bot checks; design goals in `TODO.md` "Levels").
Noted for later in `TODO.md` "Open" (decided, not built): auto bonus timed 30 s; power tower empty at rest (fill on a
catch / at the level end, 0.5 s, with a sound); brick collision (ball too deep in a brick on the desktop; no break on
grazing hits); A22 and the wisp helper per level.
