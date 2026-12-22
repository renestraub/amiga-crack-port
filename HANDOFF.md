# Handoff (2026-12-22: history rewrite done, new GitHub repo (public, ruleset), local folders swapped; grey brick cracks + flash, loop breaker, row 14/15 shadows)

Per-PR detail of v2: the PR descriptions (old repo `amiga-crack-port-private`, PRs #1-#60), `docs/GAMEPLAY_IMPROVEMENTS.md`
(item numbers, Done section), the done log in `TODO.md` (top folder, git-ignored); earlier long forms of this file in git
(`git show 63092c6:HANDOFF.md` for #48-#52, `git show 6b1be04:HANDOFF.md` for #35-#47, `git show 6cac12a:HANDOFF.md`;
`git show 84e0e1e:HANDOFF.md` for #53-#55 in detail). Commit hashes are the rewritten ones (2026-12-22); hashes in old
notes / PR texts belong to the old repo.

## Current status
- **Repos and folders (2026-12-22):** history rewritten with `git filter-repo` (personal data, AmigaOS files in `disk9/` /
  `disk10/`, 1988 hall of fame names in old blobs, commit emails → GitHub noreply; details and filter files: `TODO.md`,
  Build and tools, "Repo cleanup"). `~/prj/amiga-crack-port` = the clean repo, `origin` = new GitHub
  `renestraub/amiga-crack-port` (**public since 2026-12-22**; `main`, `v2`, tags `v0.1.0` / `v1.0.0`, release "Crack
  1.0.0" re-created; ruleset "Protect main and v2" (id 30232630): no force-push, no deletion of `main` / `v2`, no
  bypass, pull requests not required, so docs commits straight to `v2` still work; ruleset "Protect version tags"
  (id 30232774): `v*` tags cannot be deleted or moved, new ones can be pushed; to fix a wrong tag, disable it first). `~/prj/amiga-crack-port-old` = the old folder, `origin` = `amiga-crack-port-private` (issues, PRs #1-#60,
  old releases). **Never push from the old folder to the new repo.** The ignored files (`_backup/`, `Kickstarts/`,
  `port/ios/Local.xcconfig`, `TODO.md`, `PROJECT_STATE.md`) are in the new folder only. `v2` trees of both folders are
  identical (checked 2026-12-22); the new repo has 191 commits on `v2` (old 196). After the folder rename: tool paths
  (`.buildtools/venv`, caches) all point at the new folder; `make desktop-build && make test` pass (79,303 + 39 checks).
- **PR numbers restart** in the new repo (next PR = #1 there); the `#nn` in commit subjects / docs refer to the old repo.
- **`main`** = faithful version, `v1.0.0` (fixes only). **`v2`** = improved version. New work on `feature/<name>` from
  `v2`, one PR per branch with base `v2` (no stacked PRs). No other local branches, no stashes in the new folder.
- **GitHub Actions:** the private repo budget was used up 2026-12-21; cuts 1 + 2 done (`paths-ignore` for docs, merge runs
  only on cache-key changes, #56); cut 3 not needed: the repo is public, standard runners are free. The new repo's first run (`v2` push of `84e0e1e`) passed (3 min).
- **Commits on `v2` since #55** (all pushed, `origin/v2` = `v2` = `84e0e1e`):
  - `04323ff` CI: fewer runs + docs for #54 / #55 (#56).
  - `9a9c0dd` Shadows: brick rows 14 and 15 cast one too (the original's `ShadowAll` stopped at row 13).
  - `7693dd9`, `3a4c1f9` Ball loop breaker (`docs/BALL_MODEL.md`): a paddle hit at another angle size resets the count;
    then a ring of the ball's state at the last 32 wall / brick reflections: a repeated state (real loop) turns the ball
    once; fallback after 15 s without progress: at most one turn per second. 40 runs × 30,000 frames: turns 10,738 →
    544, no run ends in a loop; `emu_compare` identical, +170 cycles per frame, BSS +132.
  - `2a469ac` Grey bricks (#57): 4 crack patterns × 7 stages (tiles 22..49, `make_game.py crack_walk`, fixed seed), the
    pattern by cell + level (no `rnd()`), a new stage on every hit up to 8 hits (`CRACK_ST`); `z[366 + cell]` = the tile;
    a white hit flash, 3 steps of 2 frames (`cg_hit_mask`, `fkeep`). Amiga: fade codes 65..69, `drawn_k` 16 bits, game
    block 145,492 bytes (ends `$53854`).
  - `535c750` CI fixes (#58): `original.sha256` for the new crack tiles; `flow_test` overread (intro 2 dummy animation,
    crashed on Linux); CLAUDE.md rule: clean build + the workflow's checks before pushing a PR.
  - `2540f5f` Repo cleanup: source headers without the 1995 address; `Crack.adf` hall of fame names → ` CRACK  `
    (blocks 185-187, now equal to `amiga/data/Datas/Hiscore`); `docs/TODO.md`, `docs/PROJECT_STATE.md` moved to the top
    folder and git-ignored; `LICENSE` (MIT for the port), README credits + licence scope (original data: abandonware,
    non-commercial). Rights decision (René 2026-12-22): Linel / coconut game / "Chris" code all stay.
  - `84e0e1e` Screenshots: intro 1 copyright line "(c) by Rene Straub 1988", v2 screenshots rendered again.
- **#54 audio** (old repo): `cg_mixer.c` `MASTER_GAIN 0.2f`, `SIDE_NEAR` 75 / 25, effects placed by x (`sfx_at`); Amiga BSS
  limit `$7E000` (`MEM_BSS_TOP`). **#55** Linux desktop app built in a Debian 12 container, start-tested in CI only.
  **#53** iPad touch pad. Details: `git show 84e0e1e:HANDOFF.md`.

## Key technical findings (verified, do not re-investigate)
- **History rewrite:** re-running it needs a fresh `--no-local` clone and the filter files in
  this folder's `.git/filter-repo/rewrite-2026-12-22/` (`mailmap`, `blob_cb.py`, `scan.py`; the clean folder became
  `~/prj/amiga-crack-port` in the swap). Not a force-push in place: GitHub's
  `refs/pull/*` keep old commits reachable. Commit with the noreply email (pushes with the private one are declined).
- **Audio levels:** before #54 the mix sat at 0 dBFS. The Tarzan cry in intro 2 is part of song A (music). Effects
  channels (original): paddle / brick / explosion 0, wall 1, plopp 2, shot 3. The flow trace compares native vs WASM at
  run time: mixer changes need no golden file update.
- **Amiga memory:** above the BSS only `MEM_G_RUB` ($7E000..$7E600, game), the HITEST list (test only) and `TIMING`
  ($7FF00, 24 bytes); $7BF00..$80000 has no boot use. Packed loads read just below `$78000`. Only 512 KB chip RAM
  (`$0..$7FFFF`) is guaranteed.
- **Music file:** 104.7 of 106 KB samples are played by the two songs: not worth stripping.
- **vbcc:** no `/17` (`__divu` link error): use `(c*241)>>12`; `(void)x;` gives warning 153. No multiplications / indexed
  loops in drawing code (CLAUDE.md cost model).
- **Blitter bob clipping:** mask a row's last word (`BLTALWM`; right cut `0xffff << s`); left clip from word −1 with
  `BLTAFWM = (1<<s)-1`.
- **Amiga bench** (2026-12-20, HARD, 20,000 frames): two balls median 59.8 / 95 % 81.5 / 99 % 95.0 / max 235.7, 0.12 % over
  112. vbench runs in warp (snapshots every ~17 frames); real frames: `VPLAY_REALTIME=1 vplay`.
- **vAmiga mouse:** > 127 counts per frame wrap (8 bits); `amiga_run.sh` sets velocity 66 (`MOUSEVEL`).
- **Menu copper (Amiga):** colours 13 / 27 carry the side gradients; free for sprites: 20, 30, 31. Checking the menu
  without René: `vplay "600:click,1000:click,2200:click"` → menu by ~2850.
- **Dead ends:** `port/amiga/test/profile_game.py` no longer links; `test_intros.py` hangs in intro 1's fade out;
  `ctool.sh` may not rebuild after `git stash` (touch the source); vbench `VBENCH_CLICK` does not reliably reach a game.

## Not yet seen / confirmed by René
- Grey brick cracks + hit flash (`2a469ac`) and the loop breaker (`3a4c1f9`) in play; no Amiga bench recorded for the
  crack drawing in this file.
- #54: gain on the iPad, stereo / effect placement by ear. #55: the Linux app on a real Linux desktop.
- #53 iPad touch; #52 in vAmiga and the iOS STAGE tap area; #51 low-ball slowdown; key T mouse display; the hammer pointer
  and the falling bonus (#45-#47) on a real Amiga; older items in `TODO.md`.

## Exact next step
1. Repo public + ruleset done (2026-12-22): Actions minutes are free now, cut 3 in `TODO.md` is moot. Close the
   `TODO.md` items "GitHub Actions minutes" and "Repo cleanup" (folder swap, public, ruleset done).
2. René listens to #54: `make ios-run DEVICE=1` (iPad, low volume), `make desktop-run START=game` (headphones). Tune in
   `port/core/cg_mixer.c`: `MASTER_GAIN`, `SIDE_NEAR`, on a new `feature/` branch.
3. Then René picks the next item (`docs/GAMEPLAY_IMPROVEMENTS.md`; open list in `TODO.md`, e.g. the auto bonus paddle
   glide, the hall of fame name entry drawing error, laser bonus improvements, later: higher resolution graphics for the
   non-Amiga ports). `git switch -c feature/<name> origin/v2`, show a proposal first, code only after René's OK.
4. Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing.
