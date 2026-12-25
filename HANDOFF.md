# Handoff (2026-12-25 evening: #58-#61 merged; before: #52-#57, #30-#51)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in
`TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (`589f902` covers #52-#57 and
the worktrees, the one before #50), `git show 747de73:HANDOFF.md` (#15-#20), `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `1461853` (#61). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2`; handoff updates through a PR too. **No commit / push / PR
  without René's OK.** This file: branch `feature/handoff-dec25b`. No worktrees left.
- **Merged today (afternoon):**
  - #59 **intro 1 removed on all targets.** Desktop / web / iOS start with intro 2; `CG_START_*` / `CG_FS_*` and iOS
    `CRACK_START_*` / `CRACK_SCREEN_*` are one lower (web `wa_screen() === 2` = game); asset ids from 10 on one lower.
    Amiga: the bootblock's loading screen stays while the list, `music.pk` and `intro2.pk` load (34 tracks at the
    start), `intro2_run` ends it (`boot_screen_end`); the music preload and the second loading screen are gone. The
    loading text has intro 2's per-line gradient ($EEE..$33E, bar $55E).
  - #60 **no publisher name, intro 1 assets gone:** "by LINEL" painted out of `art/menu_stone.png`; the HTML intro 1
    page, `make_intro1.py`, converted intro 1 graphics / tables, `make_icon.py`, intro 1 doc + screenshots and
    `amiga/disk/Crack.adf` (+ `extract_disk.py`, `adf_decode_gfx.py`) removed. `amiga/source`, `amiga/data` stay.
  - #61 **scroller text stored as is:** `art/intro2_scroll.json` (`[text, frames]` per 18-letter line); no publisher
    credit, no M. Grimmer (README credits too); each name stands 50 frames, headings 40.
  - All checked with the full CI sequence from a clean build (83,257 + 962 checks, assets ok); René: "all ok" for #59.

## Key technical findings (verified, do not re-investigate)
- **Bootblock is full:** 1024 bytes incl. the `$VER` string (a dev build's version is ~45 bytes). The loading text is
  stored as glyph rows 1..7 only (20 x 7 bytes, line $8D); `BOOT_COP` 180 (`memmap.h`, `boot.s` checks it);
  `MEM_BOOTSCR` reserves 496 bytes at $410 (about 420 used). Any new boot screen feature needs bytes found elsewhere.
- **Intro 2 timing:** the scroller ticks once per frame from counter 900 (`cg_intro2.c print_tick`): a letter 2 ticks,
  a stop of n frames 2 + n. Herby 5's walk starts at the fixed `WALK_START = 2700 - 348 + 100 = 2452`, timed to
  STARRING; `make_intro2.py WALK_SHIFT` simulates the text and stops the build if they drift. The intro ends at about
  counter 2788. The C form makes STARRING / HERBIE STONE stand 100 / 250 frames (the HTML reference 40 / 80).
- **Topaz font** (copyright line) now lives in `port/web/intro2/index.html` (`const FONT`); `make_gamedata.py
  topaz_bitmap` reads it there. `art/icon.png` has no generator any more (artwork).
- **Headless vAmiga on the real ADF:** `.buildtools/vamiga-6691bdd/build/vplay Kickstarts/kick13.rom
  build/amiga/crack.adf <frames> <outdir> "" f1,f2,...` writes `snap<f>.ppm` (1824 x 313); the loading screen shows
  from about frame 200, intro 2 runs by frame 1000.
- `port/web/app/test_wasm.py` needs `wasmtime` (not in the venv; CI does not run it).
- **Save / resume (#53):** `CgFlowSnap` = whole `CgGame` as bytes, pointers set again by `cg_relink`; refused on any
  mismatch; not in vbcc builds. **Hall of fame (#56):** the row's name = the sign's plane 3 copied (`row_n`).
- **Colours for overlays:** 0-7 the same in every level (0 black, 1 $FFF, 2 $DDD, 3 $CCC, 4 $FCA, 6 $C97, 7 $777)
  + halfbrite; sprite pair 6/7 only 29..31. Bricks: x 32 + 16 c, y 7 + 8 r.
- **vbcc:** no multiplications, no indexed loops, many pointers -> own function; `%` not linked; offsets > 32 KB need
  their own pointer. **Bench A/B** compares only on the same game path (+-8 lost frames = noise).
- **Pre-PR checks:** `make clean && make build && make test && make check-assets && make converted`, `git status
  converted/` clean; asset changes on purpose: `port/scripts/check_assets.sh --update-original` (after `make clean`,
  else stale `build/*/assets/<old screen>` folders end up in the hashes). **Push only to an open PR** (`gh pr view <n>
  --json state`); René merges without saying so. **Squash merges:** `git branch -D` after `git diff <tip> <merge>` is
  empty. **zsh:** no word splitting of `$var`, an unmatched glob aborts the `&&` chain.

## Not yet seen / confirmed by René
- Intro 2 with the new scroller / walk timing and the menu without "by LINEL" on screen (#60 test plan box);
  the start's loading time without intro 1 on vAmiga; Linux arm64 slowness; OS-free boot on a real Amiga.

## Exact next step
1. Clean up: `git branch -D feature/no-intro1 feature/no-linel feature/credits-grimmer` (all three checked: no diff to
   their merges `814ec3c`, `32fdc6c`, `1461853`), then this branch after its PR.
2. René picks the next v2 item (`TODO.md`): menu values react only to their buttons / value, not the label (all
   targets: `cg_menu.c` hit test, Amiga `menu.c`); the Amiga save (settings + hall of fame at the disk's end, raw MFM
   writer in `rawdisk.c`); enemies (item 5); iOS: pending name entry save, name keyboard vs hardware keyboard.
3. `git switch -c feature/<name> origin/v2`; proposal first, code after OK; before a PR the full checks; Amiga drawing
   changes: `make amiga-bench BASE=origin/v2`.
