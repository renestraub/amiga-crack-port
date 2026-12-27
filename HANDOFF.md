# Handoff (2026-12-27: #80 memory map at link time and #81 About / How To Play pages merged; next: René picks)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (`8d44c4e`: #74-#78).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `d246964` (#81). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2`. **No commit / push / PR without René's OK.** CI runs only
  on pushes to `main` / `v2` / tags and on PRs (a pushed feature branch without a PR costs nothing).
- Merged today: **#80** (Amiga memory map placed at link time) and **#81** (About / How To Play pages, every target incl.
  the Amiga; René tested desktop, web, iOS, vAmiga).
- Local only: `feature/code-review` (report `docs/CODE_REVIEW_2026-12-26.md`, René reviews it online). Merged, can go
  (René deletes): local `feature/amiga-memory`, `feature/about-screen`; remote
  `origin/feature/{amiga-disk-write,enemies,backgrounds,prerelease-tags,amiga-enemies,amiga-memory,about-screen}`.

## Key technical findings (verified, do not re-investigate)
- **Amiga memory (#80):** fixed only what hardware / boot fix (vectors, loading screen `$410`, stack `$600..$1000`, program
  `$1000`, `TIMING` / `LOADLOG` `$7FF00`). Code, data, BSS one link from `$1000`, then `MEM_TRACKS`, then each screen's
  regions of `memmap.h` from `__arena` in file order, every screen from `__arena` again, up to `LOAD_TOP` `$7FF00`.
  `make_memmap.py` writes `build/work/amiga*/link.ld` (template `port/amiga/link.ld`, line `/* regions */`) before the
  link: link-time constants, the code addresses them absolutely (bench: no difference). `check_memmap.py` checks against
  the link map (`__end` from the map: the `.bss` size leaves out the final `ALIGN(8)`) and prints the free bytes per
  screen. A new region: `extern <type> sym[]; #define NAME sym /* map <phases> <size>: text */` in `memmap.h`; nothing
  else to touch. The music needs no relocation: `cg_music.c` reads its pointers as offsets from `MUSIC_BASE` `$20000`.
- **Room now (with the pages):** code + data `$1000..$1EF74`; the code limit is the program's room on the disk
  (`$1000..$24000`, `make_adf.py` PROGMAX): 20,620 bytes free. Free per screen: intro 2 48,192 (tightest), menu 56,664,
  hall of fame 61,304, game 103,392.
- **Emulator tests** (`port/amiga/test/*.py`) link with the build's `build/work/amiga/link.ld` (run `make amiga-build`
  first) and take the regions' addresses from their link map.
- **Already failing before #80 (open in TODO.md):** `make amiga-faulttest` case `start-copy1` (`raw_ok 2 < 3`);
  `emu_compare.py` differs at frame 417 (seed, `loch_cnt`, `hole_frame`).
- **About pages (all targets):** core `cg_info.c` + `cg_info_render.c`; layout = data (`make_menu.py layout_block`,
  menu.bin section 9), pictures section 8, small font section 5, page gradients sections 6 / 7. Amiga: pages drawn
  into `MEM_M_PAGE0/1` (hidden, each first a copy of the whole empty picture), own copper list `MEM_M_PCOP`; colours
  14..16 per enemy row, 17 = `$DDD`, 18 = `$FFF`; 20 / 30 / 31 are the pointer's.
- **Menu font kerning rule** (matches 36 of 38 old pairs): narrowest gap on the letters' own rows, mean with rows
  above / below as contact, target 2.75, tie to the wider gap. Digits / '.' by `adjust`.
- vbcc: no multiplications / indexed loops in hot code, `%` not linked; Amiga profiling `profile_game.py`; bench
  `make amiga-bench` (see CLAUDE.md).

## Exact next step
René picks the next v2 item from `TODO.md` "Open". Candidates:
- **CRACK² logo** in intro 2 (yellow superscript 2 after the vine Herby leaves): proposal + preview first.
- **First v2 beta** tag `v2.0.0-beta.1` (when René decides; check the pre-release release job).
- Gameplay: the gentle launch; the levels check (reachability, headless play per level / difficulty).
- The two old test failures above (`start-copy1`, `emu_compare`).
