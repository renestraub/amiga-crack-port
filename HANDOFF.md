# Handoff (2026-12-25 night: #62-#67 merged; before: #58-#61, #52-#57, #30-#51)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in
`TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (`1570989` covers #59-#61,
`589f902` #52-#57), `git show 747de73:HANDOFF.md` (#15-#20), `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `d507cfd` (#67). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2`; handoff updates through a PR too. **No commit / push / PR
  without René's OK.** This file: branch `feature/handoff-dec25c`. No worktrees, no other branches (local or remote).
- **Merged tonight** (each with the full CI sequence from a clean build; last: 83,312 + 966 checks, assets ok):
  - #63 **iOS rounded corners** on every screen's picture (12 pt, continuous curve, `GameView.swift`); iOS intro 2
    without its copyright line and black rows (`crack_set_picture_only` / `cg_flow_set_picture_only`, 208 rows).
  - #64 **app icon**, all targets except Amiga: master `art/icon.png` (Rubik Mono One "C", SIL OFL, stylised paddle),
    `tools/assets/make_icons.py` → iOS catalog (on $D8D8D8, 82 %), Linux 256 px (AppImage / Flatpak), web favicons +
    apple-touch-icon. Variants (flat etc.) archived in `_backup/icon-variants/` (scripts + README there).
  - #65 **menu values** react only to their buttons and value letters, not the label (`cg_menu_value_at`); START /
    HISCORE keep the whole line; hover still lights the line; iOS stage-letter tap still opens the A-G picker.
  - #66 **iOS pending name entry resume:** leaving the app during the hall-of-fame entry writes `entry.json`
    (score + typed name); the next start goes straight back to the entry (`crack_entry_state` / `crack_resume_entry`,
    `cg_flow_resume_entry`, `cg_hiscore_set_name`). René: "works".
  - #67 **Amiga disk read errors:** after all retries the boot loading screen shows `READ ERROR TRACK n` (AmigaDOS track
    = cylinder × 2 + side; René keeps this numbering) with a red bar, everything off (fixes music over the error);
    separate retry counts for decoded and read-ahead track, recalibration fix; `FAULT="track:count[:data|sync]"
    port/scripts/amiga.sh` → `crack_fault.adf`; loadtest 1-14, `make amiga-faulttest` (7 cases) pass.
- René's phone: hall of fame restored from the 17:36 backup, test rows (UUUUUU, 12,520) removed, list kept at 100.

## Key technical findings (verified, do not re-investigate)
- **vAmiga's drive display shows the cylinder;** our track numbers (error screen, `FAULT=`) are AmigaDOS 0-159.
  Fault cases: hall of fame copies 159 / 158 (`feature/amiga-disk-write`; before: HILIST 25), MUSIC 26, INTRO2 48,
  MENU 55, PIC0 90.
- **iOS device files:** `xcrun devicectl device copy from|to --device <id> --domain-type appDataContainer
  --domain-identifier ch.straubr.crack --source … --destination "Library/Application Support/<file>"` (hiscore.json,
  settings.json, entry.json); relaunch with `devicectl device process launch --terminate-existing ch.straubr.crack`
  (no save on that kill). A running app rewrites entry.json when it goes to the background. zsh: write the arguments
  out, never `$A` holding several (no word splitting).
- **Hall of fame:** a name qualifies only above the list's lowest score (phone list ended at 12,000 points).
- **Bootblock is full** (1024 bytes incl. `$VER`); `MEM_BOOTSCR` 496 bytes at $410 (the error screen reuses it).
- **Intro 2 timing:** scroller from counter 900, Herby 5 walk at `WALK_START` 2452, `make_intro2.py WALK_SHIFT` checks.
- **Headless vAmiga:** `.buildtools/vamiga-6691bdd/build/vplay Kickstarts/kick13.rom <adf> <frames> <outdir> "" f1,f2`.
- **vbcc:** no multiplications, no indexed loops, many pointers -> own function; `%` not linked.
- **Pre-PR checks:** `make clean && make build && make test && make check-assets && make converted`, `git status
  converted/` clean; Amiga loader changes also `make amiga-loadtest amiga-faulttest`. **Push only to an open PR**;
  René merges without saying so. **Squash merges:** delete a branch after its patch-id equals the merge commit's.
- Previews for René go to `build/preview/...` in the repo (he cannot open the scratchpad).

## Not yet seen / confirmed by René
- Intro 2 scroller / walk timing and the menu without "by LINEL" (#60); start loading time without intro 1 on vAmiga;
  Linux arm64 slowness; OS-free boot on a real Amiga; the new icon on Linux / web.

## Exact next step
1. Merge this handoff PR (branch `feature/handoff-dec25c`), then `git branch -D` it.
2. René picks the next v2 item (`TODO.md` Open): the Amiga save (settings + hall of fame at the disk's end, raw MFM
   writer in `rawdisk.c`); disk errors left: no disk / drive not ready, level change during a background load;
   enemies (item 5); iOS: own name keyboard vs hardware keyboard; iOS release build.
3. `git switch -c feature/<name> origin/v2`; proposal first, code after OK; before a PR the full checks; Amiga drawing
   changes: `make amiga-bench BASE=origin/v2`.
