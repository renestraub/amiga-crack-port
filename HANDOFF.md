# Handoff (2026-12-31: #118..#125 merged, v2 consistent; level bot still local; next: fit the player on all recordings)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (release flow and earlier findings: `17e4e81`).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `8dbc5ac` (#128), local `v2` the same. New
  work: `feature/<name>` from `origin/v2`, one PR each, base `v2` (squash merge). **No commit / push / PR without
  René's OK.** Before a push: the full check sequence of CLAUDE.md. Merged branches deleted (local and remote,
  2026-12-31); left: `feature/level-bot` and this handoff's branch.
- **Merged 2026-12-31:** #118 compact CLAUDE.md; #119 enemy gap (NORMAL 55..65 s, HARD 30..40 s); #120 auto bonus
  30 s; #121 power tower empty at rest; #122 grazing hit (a side hit steeper than 10° only reflects); #123 brick rows
  from y 7 (`BRICK_T`, ball and laser); #124 Amiga sprites at HSTART = x + 128 (`SPR_X0`); #125 `side_any` on
  `BRICK_T`. Checked on `31730b6`: `make test` (88,466 flow, 983 bridge checks), `emu_compare.py --steps` identical
  (script 0 / 2, demo), `make amiga-build`; pixel probes: no ball pixel on a live brick in 30,000 frames, 628 laser
  hits all touching.
- **Then merged:** #126 handoff; #127 the helper wisp as a magnet; #128 ball dent (a brick / paddle hit squeezes the
  ball, `CG_DENT`), frame step key `.`, paddle hit from y 177. **Open:** #129 `feature/ball-shadow-cut` (the ball never
  darkened by a shadow; Amiga +0.4 lines per ball); `feature/ball-dent-cost` (the dent byte holds the drawn shape,
  `CG_SNAP_VERSION` 2; Amiga −0.6 lines, the dent's drawing now costs nothing measurable).
- **`feature/level-bot`** = `753dcf9` (2026-12-31 08:23), one commit on `ca0c241` (#117), 8 behind `v2`, **local
  only, not pushed, no PR** (ask René first). Contents: level bot + `make level-report` (`docs/LEVELS.md`), input-only
  recordings (`--record` / `--replay`, desktop `REC=1`), `replay.c`, `fit_player.py` + `make fit-player` (replays each
  recording with the build in its header: worktree `build/work/replay/<hash>`, cached).
- **René's recordings:** `_backup/play_2026-12-31/` (15 `.rec`, NORMAL: 2026-12-30 A01 A02 A05 A07 A11 A22, 2026-12-31
  A09 ×2 A12 A18 A29 A30 A32; `build/work/play/` is empty). `human.txt` / `report.txt` there = the fit of 2026-12-30
  22:55 from the first 6 only (4 lost balls, 7 bonuses: `late` / `bonus` not fitted). Never into git (hall of fame).

## Key technical findings (verified, do not re-investigate)
- **Brick geometry:** cells 16 × 8 from x 32 + 16 c, y 7 + 8 r (`BRICK_T`), as every target draws them; the top wall
  at y 6 (`FIELD_T`, only walls). The ball is a 6 × 6 box (drawn corners rounded); a ball "in" a brick on screen is a
  destroyed brick still fading (10 frames). Laser bolts 4 × 5, rows 0 / 4 only the middle 2 px (`bolt_hit`).
- **Amiga sprite x:** with DIWSTRT `$81` a sprite shows at x = HSTART − 128 (vAmiga: aim dots vs ball bob, bolts vs
  paddle bob); the renderers' 2 h − 129 = HSTART 2 h − 1. Intro 2 has its own measured offsets.
- **Pixel checks:** the probes of 2026-12-31 render frames with `cg_render` and compare `CgRender.layer` / `.base`
  (public). Amiga: `make amiga-bench SNAP=f1,f2,..` → `snap<f>.ppm` 1824 × 313, screen pixel (x, y) = texel
  (372 + 4 x, 44 + y), colours 12-bit × 16 (host × 17); the bench build paints colour 0 green / red (timing), so
  colour-0 pixels are unreliable. `find build/work -name 'snap*.ppm' -delete` afterwards (1.7 MB each).
- **Stale objects:** `cbuild_obj` rebuilds by mtime; a source edited twice within a second (sed swaps) keeps the old
  `.o`. After such edits `rm -rf build/work/cobj build/work/cobj-asan build/work/ctools*` before trusting a test.
- **Demo:** neighbouring seeds play the same demo; the demo always plays `art/demo_level.json` (`level` only names it).
- **Recordings replay exactly only with their own build** (header `"build"`); `fit_player.py` handles it. Relative
  paths to `ctool.sh replay` fail (it cds into `port/`).
- **Snapshot check (`cg_valid`):** every `CgGame` layout change so far exposed an unvalidated field (bridge test
  `snapshot_edited`): add a `cg_valid` line for every new field.
- **68000:** `emu_compare.py --steps/--profile` for logic cost; `make amiga-bench` cannot compare logic changes (another
  build plays another game, also by its catch-up frames). `__divs` fast path ~270 cycles; vbcc: `*2^n` = shift,
  signed `/2^n` = `__divs` (keep `>>`), `*11` = mulu. Amiga stack high-water: game 816 of 2,560 bytes.
- Do not run two `make amiga-*` at once. zsh: no word-split of `$VAR` (use `${=VAR}`), unmatched globs fail.
  Headless Chrome does not load pages here: browser checks are René's.
- Code style (René): explicit comparisons (`c == 0`), no comma operator, readable steps over compact tricks.

## Exact next step
1. Rebase `feature/level-bot` onto `origin/v2` (the ball model changed: #122, #123, #125; check `make test`), then
   copy `_backup/play_2026-12-31/*.rec` to `build/work/play/` and run `make fit-player` on all 15 recordings
   (`port/tools/levels/fit_player.py`; each replays with its own build). Show René the fitted player and the
   per-level times (A1 < 1 min for a normal player; A2 = the limit for easy levels).
2. `make level-report HUMAN="$(cat build/work/play/human.txt)"` and compare with `docs/LEVELS.md`.
3. Then the Stage A redesign (bands, static checks, bot checks; goals in `TODO.md` "Levels"). Other open items:
   `TODO.md` "Open" (laser vs enemies bolt width, bonus introductions, wisp magnet). Ball dent done: #128, the ball
   never in a shadow (#129), the Amiga's dent drawing cost trimmed (`feature/ball-dent-cost`).
