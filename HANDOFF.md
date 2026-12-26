# Handoff (2026-12-26 late: #78 merged, enemies on the Amiga; #74-#76; before: #62-#67, #58-#61, #52-#57, #30-#51)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in
`TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (`d507cfd`..: #62-#67,
`1570989` #59-#61, `589f902` #52-#57), `git show 747de73:HANDOFF.md` (#15-#20), `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `6ea160c` (#78). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2`; handoff updates through a PR too. **No commit / push / PR
  without René's OK.** This file: branch `feature/handoff-dec26b` (PR when René says so). Local also `feature/code-review` (report
  `docs/CODE_REVIEW_2026-12-26.md`, not pushed: René reviews it online with Claude, fixes then). Remote leftovers of
  merged work: `origin/feature/{amiga-disk-write,enemies,backgrounds,crt-colours,prerelease-tags,amiga-enemies}` (René deletes).
- **Merged** (each with the full CI sequence from a clean build; last: 83,405 + 972 checks, assets ok, `converted/` clean):
  - #74 **Amiga hall of fame save:** own track writer (`rawdisk.c rd_write`, `mfm.c`), two copies on tracks 159 / 158
    with sequence + checksum, read back. Needs a real Amiga test (write precompensation, /CHNG, /WPRO).
  - #75 **licence-free background pictures** (12 public-domain plates in sepia; René's PR).
  - #76 **Enemies in v2** (`docs/ENEMIES_V2.md`): six new enemies on desktop / web / iOS, data in
    `tools/assets/enemies.json` → `FOE1` block appended to `enemy.bin`; core `cg_game.c` behind `CG_ENEMY2` (0 under
    vbcc: the Amiga keeps the original enemies). Casts: EASY the shell turtle after a lost ball (+ the bat as loop
    breaker), NORMAL bat + will-o'-wisp, HARD bat + boulder + hawk + mason beetle. René played each on its test level.
  - #78 **Enemies on the Amiga** (`docs/ENEMIES_V2.md` section 11): sprites 2 + 3 (a wide one on both), colours 21..23,
    the beetle's scaffold; `CG_ENEMY2` 1 everywhere; two at once only as a pair of one narrow type, on every target
    (René); v2 pictures with 10 sepia shades (23 free); logic 151 -> ~110 lines (v2 94), frames over 313 0.5 % in the
    bench (`ENEMY=1` 1.3 %): René "ok for now"; `make amiga-bench ENEMY=1`. CI green; René played HARD in vAmiga: ok,
    a slight frame loss when an enemy comes out of the hole (TODO, open).

## Key technical findings (verified, do not re-investigate)
- **Enemies:** path segments MOVE ARC HOVER PATROL SHADOW JUMP LEAVE AIM (hawk) WISP (wisp) WALK (turtle) BUILD
  (beetle); type flags 1 loop breaker, 2 cracks, 4 poses, 8 pull, 16 helper, 32 mason (left-facing frames mirrored by
  `make_game.py`). Own RNG `foe_rnd` (the game's `rnd()` order unchanged). Never downwards (`foe_bounce`), solid only
  above y 134 (`foe_solid`; the turtle below too, only for falling balls). The test block is the `FOE1` block's last
  part, so a flow test appends its own (`foe_test_set_per_level`). A beetle spawns only when it can build (`foe_can`).
- **Test levels:** `CRACK_TEST_LEVEL=enemy_bat|enemy_boulder|enemy_loop|enemy_hawk|enemy_wisp|enemy_turtle|enemy_beetle`;
  the set `CRACK_TEST_LEVEL=enemies` = Stage A 1..10 one enemy each (HARD; cheat C, then X / Y). Test-only level
  fields `difficulty` / `enemies` / `loop` / `lost` (`levels.py` rejects them in stage files). `make desktop-run`
  rebuilds the assets: export the variable for the whole command.
- **Asset hashes:** every `enemies.json` / art change moves `enemy.bin`: `port/scripts/check_assets.sh
  --update-original`. In a rebase, regenerate `original.sha256` per conflicting commit (no hand merge).
- **Enemy art:** drawn by Claude as Python grids (scratchpad scripts `hawk.py`, `wisp.py`, `turtle.py`,
  `beetle.py`); René judges size by the in-game 1:1 view (boulder 24 px was too large, 20 x 14 ok; hawk 24 x 12 ok).
- **vAmiga's drive display shows the cylinder;** our track numbers (error screen, `FAULT=`) are AmigaDOS 0-159.
- **Bootblock is full** (1024 bytes incl. `$VER`); `MEM_BOOTSCR` 496 bytes at $410.
- **Headless vAmiga:** `.buildtools/vamiga-6691bdd/build/vplay Kickstarts/kick13.rom <adf> <frames> <outdir> "" f1,f2`.
- **vbcc:** no multiplications, no indexed loops, many pointers -> own function; `%` not linked. Divisions go to
  runtime.s `__divs` (fast path `divu.w` since `feature/amiga-enemies`, else a ~1000-cycle loop): none in per-cell scans.
- **Amiga profiling:** `port/amiga/test/profile_game.py --frames 3000 --hard --balls [--slow N]` = 68000 cycles per
  function (no DMA); the bench's logic line = real lines. Logic code that is cheap on the host can cost lines here.
- **Pre-PR checks:** `make clean && make build && make test && make check-assets && make converted`, `git status
  converted/` clean; Amiga loader changes also `make amiga-loadtest amiga-faulttest`. **Push only to an open PR**;
  René merges without saying so. **Squash merges:** delete a branch once its tree equals the merge commit's.
- **iOS device files:** `xcrun devicectl device copy from|to --device <id> --domain-type appDataContainer
  --domain-identifier ch.straubr.crack ...` (hiscore.json, settings.json, entry.json).

## Not yet seen / confirmed by René
- The enemy mix in real games per difficulty (only test levels so far); the wisp's pull strength; the turtle's use
  ("nice effect, not sure how helpful"). The hall of fame save and the OS-free boot on a real Amiga.

## Exact next step
1. Commit + PR this handoff (`feature/handoff-dec26b`) when René says so; after the merge `git branch -D` it.
2. René picks the next item (`TODO.md` Open). Candidates: the frame loss when an enemy leaves the hole (first:
   `profile_game.py --frames 3000 --hard --balls --slow 141800` to see what runs in the slow frames; suspects
   `foe_spawn` -> `foe_can` -> `foe_build_ok` over all cells, `draw_gate` / `draw_hole`); the gentle launch (reuse the
   resume's wake `RESUME_F` / `WAKE_F` in `cg_game.c`); the About screen (version, authors, how to play, licence); the
   code review fixes (`feature/code-review`); stone chips on an enemy's break.
3. `git switch -c feature/<name> origin/v2`; proposal first, code after OK; before a PR the full checks.
