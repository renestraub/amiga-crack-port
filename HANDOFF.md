# Handoff (2026-12-25: #52-#57 merged; before: #30-#51)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in
`TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (the one before this covers
#50 in detail), `git show 747de73:HANDOFF.md` (#15-#20), `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `70dfea2` (#57). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2`. Handoff updates go through a PR too. **No push / PR
  without René's OK.** This file: branch `feature/handoff-dec25`.
- **Worktrees** (made for parallel work, all pushed): `~/prj/crack-wt/<name>` for linux-flatpak, ios-save-resume,
  ios-demo-exit, intro-music-off, ios-name-keyboard and easy-aim-mark (all merged). Each has `.buildtools`,
  `Kickstarts` (and for iOS `port/ios/Local.xcconfig`) symlinked from the main checkout; `/Kickstarts` is in
  `.git/info/exclude`. Previews: `~/prj/crack-wt/*-preview/`, PR drafts `~/prj/crack-wt/PR_DRAFTS.md`.
- **Merged today:** #52 Linux Flatpak `io.github.renestraub.Crack` (CI job `flatpak`, x86_64 + arm64, start test;
  release attaches `.flatpak`; `--share=ipc`); #53 iOS save and resume (item 24, René: works on the device); #54 iOS
  X in the demo; #55 intro 2 honours a stored MUSIC OFF; #56 hall of fame name first + iOS name keyboard (items
  69 / 70; tried on iPhone, desktop, vAmiga); #57 EASY aim mark (item 71; 55 in the PR): the brick the waiting
  ball would hit, drawn darkened (halfbrite) with a white outline (colour 1), steady; Amiga draws it into the bitplanes
  (`game.c mark_update / mark_paint / mark_clear`), no sprite. Tried on desktop and in vAmiga snapshots; checks green.
  René tested it (also vAmiga: magnet hold + 2 balls on EASY, no stutter).

## Key technical findings (verified, do not re-investigate)
- **Save / resume (#53):** `CgFlowSnap` = whole `CgGame` as bytes; pointers `a`, `vel`, `mb` zeroed and set again by
  `cg_relink`; refused on magic / version / size / layout fingerprint / build text / checksum. Not in vbcc builds
  (`CG_SNAPSHOT` 0). Launch arguments (`--start`) skip the resume.
- **Hall of fame (#56):** the new row's name is not text: the sign's plane 3 is copied into the row (`overlay`);
  `row_n` limits the copy (Amiga `hi_overlay(n)`: (n + 2) / 2 words, last mask by n odd / even). Herby's hammer hits
  31 px left of his x, his back covers x ~185..224 of the row (stepping along the row was tried and dropped). Strike =
  his picture 18. Amiga logic check: `port/amiga/test/test_hiscore.py --keys f:rawcode,...` (no blitter).
- **iOS:** an `inputView` gets an opaque light backdrop on iOS 26: the name keyboard is a view over the picture.
  `xcrun simctl io screenshot` fails here ("Timeout waiting for screen surfaces"); simulators cannot get taps.
  Device: `DEVICE="4711C11"` (iPhone 17) or `"iPad (4)"`; `port/scripts/ios_device.sh --start menu --name-entry`.
- **Colours for overlays:** colours 0-7 are the same in every level (0 black, 1 $FFF, 2 $DDD, 3 $CCC, 4 $FCA, 6 $C97,
  7 $777; 5 = power tower) + halfbrite. Sprite pair 6/7 has only registers 29..31: 29 / 30 are dark shades the level
  pictures use, 31 cycles. Bricks: cell at x 32 + 16 c (word-aligned), y 7 + 8 r; a brick's plane 6 is 0.
- **Flatpak CI:** works on GitHub's ubuntu-24.04 runners (sysctl `kernel.apparmor_restrict_unprivileged_userns=0`);
  runtime freedesktop 25.08; flatpak-builder is CI-only (no Docker on the Mac). A branch push alone runs no CI.
- **Headless / bench:** `ctool.sh headless` rebuilds the tool (running `build/work/ctools/headless` directly may use a
  stale build). `amiga-bench SNAP=` frames count from power-on (the game starts at ~770). `AIM=1` = EASY wait bench.
- **Amiga frame time (#50):** the logic decided lost frames; left in the profile: `ball_copy`, `move_ball`, `clear6`,
  `draw_cell`. Dead ends: CPU brick fade, catch-up after every lost frame, deferral limits from 245.
- **vbcc:** no multiplications, no indexed loops, many pointers -> own function; `%` needs a division (not linked);
  offsets over 32 KB (plane 6 = 5 * PLANE) need their own pointer.
- **Bench A/B:** compares only on the same game path; otherwise +-8 lost frames are noise.
- **Pre-PR checks** include `make converted` + `git status converted/` clean. **Push only to an open PR:** `gh pr view
  <n> --json state` first; René merges without saying so. **Squash merges:** `git branch -D` after `git diff <tip>
  <merge>` is empty.
- **Build env:** `CRACK_TEST_BONUS` / `CRACK_TEST_LEVEL` for every build command of a run. `cbuild_obj` compares whole
  seconds: after a quick revert, `sleep 1; touch`. **zsh:** an unmatched glob aborts the `&&` chain.

## Not yet seen / confirmed by René
- Linux arm64 slowness; OS-free boot on a real Amiga; #46 on
  EASY / NORMAL; the 15 s auto launch (#42).

## Exact next step
1. Clean up (all PRs merged): `git worktree remove ~/prj/crack-wt/<name>` for each worktree,
   `git branch -D` the merged feature branches (check `git diff <tip> <merge>` first).
2. René picks the next v2 item (`TODO.md`): the Amiga save (settings + hall of fame at the disk's end, two copies with
   a checksum, raw MFM writer in `rawdisk.c`; open: the hall of fame there too?), enemies (item 5), saving a pending
   name entry (iOS), or hiding the name keyboard with a hardware keyboard. (More Amiga frame time: closed by René,
   2026-12-25.)
3. `git switch -c feature/<name> origin/v2`; proposal / preview first, code after OK; before a PR the full checks
   (`make clean && make build && make test && make check-assets && make converted`), Amiga changes:
   `make amiga-bench BASE=origin/v2`.
