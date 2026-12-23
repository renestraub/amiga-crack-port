# Handoff (2026-12-23: auto bonus glide #14 merged; before: loading time #4-#8, emulator tests #1-#3, CI #5/#9,
  hall of fame #10, menu copper #11, demo steering #12, intro 2 walker #13)

Per-PR detail: the PR descriptions (new repo `renestraub/amiga-crack-port`, PRs #1-#14; old repo `amiga-crack-port-private`,
PRs #1-#60), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in `TODO.md` (top folder, git-ignored). The previous long form
of this file (history rewrite, folder swap, going public, grey brick cracks, loop breaker): `git show 747de73:HANDOFF.md`.

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  (no force-push / deletion) and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
  `#nn` in commit subjects before `747de73` refer to the old repo; PR numbers restarted at #1.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved version, `origin/v2` = `139064c` (#14), local `v2`
  one commit ahead (this handoff), no open PRs. New work: `feature/<name>` from `v2`, one PR each, base `v2` (no
  stacked PRs).
- **#14 `139064c` (merged 2026-12-23): auto bonus glide** (`cg_game.c` / `.h` only). Bonus 13 used to jump the paddle under the ball in one
  frame; now `glide_to` (glide 1): a quarter of the distance per frame, `GLIDE_MIN` 3 .. `GLIDE_VMAX` 12 px, speeding up
  by ≤ `GLIDE_ACC` 1.5 px per frame; while ball 1 falls at least fast enough to arrive in half its frames to the paddle
  line (`demo_land` + `udiv`). Then it follows instantly as before. A click / another bonus ending auto (`auto_end`)
  → glide 2 (`hand_glide`) back under the pointer, only if the last input was absolute (`abs_ptr`, set by `cg_pointer`,
  cleared by `cg_pointer_rel`); `cg_pointer` only stores `gx` while gliding; a relative move cancels it. EASY pull is
  off while gliding; the demo unchanged; no `rnd()` or drawing change (no bench needed). Headless trace: 39 px in 12
  frames to the ball, 130 px back in ~19 frames.
- **Also merged since the last handoff:** #11 `3e93ca1` menu copper events v2 uses only; #12 `17a71b5` demo paddle
  steers the ball angle smoothly, dedicated demo level, enlarge bonus; #13 `9dab1e9` intro 2: Herby walks through with
  STARRING: HERBIE STONE, then the end (~61 s). Earlier PRs #1-#10: `git show 3e93ca1:HANDOFF.md`.
- **Last local checks** (2026-12-23, on `42adc35` = the content of #14, test row unset): `make clean && make build && make test &&
  make check-assets` all pass (79311 + 39 checks). `build/` is now **without** the auto test row.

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
- **Test row trap:** every build re-makes `build/assets/game` from the environment: a build in a shell without
  `CRACK_TEST_BONUS` silently drops the test row (the headless catch script then never catches the bonus).
- **Auto bonus trace:** headless `--script catch` with `CRACK_TEST_BONUS="1:13,5:13,9:13"` (seed 1) catches auto at
  frame 420; its clicks at 600 / 1200 end it. A scratch copy of `headless.c` printing `raw_x`, `glide`, `glide_v` per
  frame (built like `ctool.sh`: `cbuild_core` + `cbuild_obj -Icore/test`) shows the glide.
- **Absolute vs relative pointer:** desktop uncaptured mouse / web → `cg_flow_pointer` → `cg_pointer` (absolute, `gx`);
  captured mouse / touch / Amiga → `cg_pointer_rel`. Only absolute input ever had the jump back after auto.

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
