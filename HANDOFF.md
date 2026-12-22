# Handoff (2026-12-22: Amiga loading-time work #4-#8, emulator tests fixed #1-#3, CI: no macOS for PRs #5, Linux arm64 #9,
  hall of fame edge bars #10)

Per-PR detail: the PR descriptions (new repo `renestraub/amiga-crack-port`, PRs #1-#10; old repo `amiga-crack-port-private`,
PRs #1-#60), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in `TODO.md` (top folder, git-ignored). The previous long form
of this file (history rewrite, folder swap, going public, grey brick cracks, loop breaker): `git show 747de73:HANDOFF.md`.

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  (no force-push / deletion) and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
  `#nn` in commit subjects before `747de73` refer to the old repo; PR numbers restarted at #1.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved version, `origin/v2` = `v2` = `dd0e3b9`, clean, no other
  local branches. New work: `feature/<name>` from `v2`, one PR each, base `v2` (no stacked PRs).
- **Merged in the new repo (all on `v2`):**
  - #1 `36cf9fd` Intro 2 at 25 Hz on purpose while the logo is chipped (0 overruns, music ticks in pairs).
  - #2 `fd38040`, #3 `be54cf4` Emulator tests: `test_intros.py` and `profile_game.py` link and run again (under
    `PROFILE` background loads start nothing; profiler prefixes copied static functions per module).
  - #4 `0a48f27` Disk layout in load order (track boundaries), one-track cache in `rawdisk.c`, motor on per screen
    (`disk_idle()` after a screen's last load), load log at `$7FF18`.
  - #5 `80ae7e4` CI: the macOS job does not run for PRs (public-repo queue 4..30+ min); tags, cache-key pushes, by hand.
  - #6 `331dec5` Intro 1 ends with `music_load`; LOADING. PLEASE WAIT (`I1_LOADING`, `MEM_I1_LOAD`) while it reads.
  - #7 `10e38c2` Two track buffers (`MEM_TRACKS` $1DC00..$24000 in every phase, `MEM_CODE_TOP` $1DC00): read the next
    track while decoding the current one.
  - #8 `bcb6e70` Motor stays on after the music's background load (`bg_keep`): intro 2 load 3.57 → 3.06 s.
  - #9 `69abef8` CI: Linux desktop app also for arm64 (`ubuntu-24.04-arm` matrix in jobs `linux` / `linux-test`;
    release tarball `crack-<v>-linux-arm64.tar.gz`). CI build passed; René ran it: **extremely slow** (see TODO.md,
    Build and tools: VM vs general problem, unclear).
  - #10 `dd0e3b9` Hall of fame name entry: no yellow bars beside the new row. The sign → list row copy (`DrawBobs`)
    took sign x 32..111 incl. the board's edges (plane 3 set); now only the name x 40..103 → 184..247
    (`cg_hiscore_render.c` loop x 8..71; Amiga `hi_overlay` BLTAFWM $00FF / BLTALWM $FF00). René checked it in vAmiga.
- **Last local checks** (2026-12-22, before #10): `make clean && make build && make test && make check-assets` all pass.

## Key technical findings (verified, do not re-investigate)
- **Loading times** (vAmiga, real drive speed): a track read ≈ 215 ms however few sectors, a step 4 ms → count tracks.
  After #4-#8: start ≈ 12 s, game load 5.80 s, music 5.35 s, intro 2 3.06 s, wait after a full intro 1 1.02 s; intro 1
  at most 304 lines, 0 overruns. `make amiga-loadtest` passes.
- **Emulator tests:** the 68000 emulator has no disk: under `PROFILE` `bg_start_ex` starts nothing, `bg_finish` fails,
  `load_packed` returns at once; the tests preload what they need.
- **History rewrite:** re-running needs a fresh `--no-local` clone and `.git/filter-repo/rewrite-2026-12-22/`. Commit
  with the noreply email (pushes with the private one are declined).
- **Audio:** `cg_mixer.c` `MASTER_GAIN 0.2f`, `SIDE_NEAR` 75 / 25; effect channels: paddle / brick / explosion 0,
  wall 1, plopp 2, shot 3. Mixer changes need no golden file update.
- **Amiga memory:** above BSS only `MEM_G_RUB` ($7E000..$7E600), HITEST list (test), `TIMING` ($7FF00); only 512 KB chip
  RAM guaranteed. Packed loads read just below `$78000`.
- **vbcc:** no `/17` (`__divu`): `(c*241)>>12`; no multiplications / indexed loops in drawing code.
- **Blitter clipping:** right cut `BLTALWM = 0xffff << s`; left clip from word −1 with `BLTAFWM = (1<<s)-1`.
- **Amiga bench** (2026-12-20, HARD, 20,000 frames): two balls median 59.8 / 95 % 81.5 / 99 % 95.0 / max 235.7,
  0.12 % over 112. vbench runs in warp (snapshots every ~17 frames); real frames: `VPLAY_REALTIME=1 vplay`.
- **vAmiga:** > 127 mouse counts per frame wrap; `amiga_run.sh` sets velocity 66. Menu check without René:
  `vplay "600:click,1000:click,2200:click"` → menu by ~2850.
- **Headless hall of fame:** `ctool.sh headless --run --screen hiscore --score 50000 --frames ... --events
  "300:key:R,340:key:Backspace,..."` renders the name entry (entry opens ~frame 262); PIL is in `.buildtools/venv`.
  Backspace writing ',' (looks like '_') is the kept original quirk, not a bug.
- **Dead ends:** `ctool.sh` may not rebuild after `git stash` (touch the source); vbench `VBENCH_CLICK` does not reliably
  reach a game.

## Not yet seen / confirmed by René
- The Linux arm64 slowness: where it ran (VM? which one?), and whether x86_64 in the same setup is fast.
- Grey brick cracks + hit flash, loop breaker in play; no Amiga bench recorded for the crack drawing.
- Audio gain on the iPad / stereo by ear; the Linux app on a real Linux desktop; iPad touch; the OS-free boot and the
  loading changes on a real Amiga (Kickstart 2+/3).

## Exact next step
1. Ask René which item is next. Candidates: the arm64 slowness (`TODO.md`, Build and tools: ask where it ran, then
   check SDL's renderer / timer in `port/desktop/main.c`); the Amiga hall of fame save in raw form (`TODO.md`, Amiga
   OS-free: MFM writer in `port/amiga/game/rawdisk.c`); further loading time; or a gameplay item from
   `docs/GAMEPLAY_IMPROVEMENTS.md`.
2. `git switch -c feature/<name> origin/v2`; show a proposal first, code only after René's OK.
3. Before a PR: `make clean && make build && make test && make check-assets`; any Amiga drawing change:
   `make amiga-bench BASE=HEAD`.
