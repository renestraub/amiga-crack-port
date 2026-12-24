# Handoff (2026-12-25: #30-#50 merged; last: #50 Amiga frame time with three balls)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/GAMEPLAY_IMPROVEMENTS.md`, the done log in
`TODO.md` (top folder, git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (the one before this covers
#46-#48 in detail, earlier ones #33-#44 and #21-#27), `git show 747de73:HANDOFF.md` (#15-#20), `git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`, no more work there; `v2` = improved, `origin/v2` = `61cfb3e` (#50). New
  work: `feature/<name>` from `origin/v2`, one PR each, base `v2` (no stacked PRs). Handoff updates go through a PR
  too. **No PR (and no push for one) without René's OK.** Local branches left: `main`, `v2`, this handoff branch.
- **#50 Amiga frame time (merged, `61cfb3e`; René played the three-ball disk with the bonus row on HARD: all ok).**
  Bench against `v2` before it (HARD, three balls, 20,000 frames): frames lost 154 -> ~20, logic per frame 120 -> ~92
  lines, whole frame 99 % 302 -> ~255; `RUBBLE=1` frames over the drawing limit 158 -> 34. Four parts:
  - Core: ball 1 = `CgXBall b` in `CgGame`; `move_ball` and helpers take a ball pointer (no swapping twice a frame);
    bricks tested only when the leading side enters another cell; `row_step` / `cg_row_clear` with pointer loops.
    Behaviour identical (make test, emu_compare, 3,776 headless reference pictures, `CG_RUB_WIDE` 0 and 1).
  - Amiga copper: plain tile copied unrolled; cycle colours per copper list with the wrap written out; tower / magnet
    colours only on a change; sprite control words by `SPR_SET`, off sprites not rewritten.
  - Amiga frame loop: catch-up step (two `cg_step` after a lost frame; not twice in a row, not during the rubble);
    drawing start line per frame, 235 below the paddle (122 lines) or 245 when rows 191..199 are drawn early.
  - Bench: rubble / catch-up counters, start line per frame (`docs/C_CORE.md` bench paragraph, `CLAUDE.md`).
- **#48 loading screen from the bootblock, #46 power tower = timed bonuses (laser 60 s timer), #44 keyboard play,
  #43 iOS Fire Laser zone, #42 auto launch 15 s, #40 web app on GitHub Pages, #39 Linux AppImage, #38 levels as JSON,
  #36 settings persist, #33 HUD:** merged; details in the PR descriptions and the previous forms of this file.

## Key technical findings (verified, do not re-investigate)
- **Amiga frame time (#50):** the logic, not the drawing, decided lost frames. Per frame with three balls (68000
  cycles, profiler): swapping the balls ~1.9k, colour values ~10k, `spr_pos` + `fall_sprite` ~3k (all removed);
  `row_step` 7.7k -> 3.1k per rubble frame. Left in the profile: `ball_copy`, `move_ball`, `clear6`, `draw_cell`.
- **Dead ends (#50):** the brick fade with the CPU instead of its 5 blits (52 cycles a word unrolled: no gain);
  catch-up after every lost frame (the extra step makes the next frame late too: 154 -> 421 lost); with the early
  start line, deferral limits counted from 245 (more bricks per frame: more lost frames). The cycle colours cannot be
  staggered (all 32 slots shift every frame; that is the effect).
- **Copper slots** are irregular (WAITs only where the line changes): pointer tables from `build_copper`, no
  arithmetic. List 1's slot = list 0's + `COP_WORDS`.
- **`rub_lists`** builds one set of draw lists per step for exactly one drawing (cells, shadows, pieces old -> new).
  Two steps without a drawing (catch-up, skipping a late rubble drawing) need it to collect both steps first.
- **`RUBBLE=1`** is a stress scene (full row over an open field): its log starts at effect frame 1 (the clear runs in
  frame 0), and ~12 frames per run with a full brick redraw are the bench's own scene. Real play (normal bench):
  rubble frames reach at most ~113 lines of drawing.
- **Profiling a core function on the Amiga:** `port/amiga/test/profile_game.py --balls --hard --slow N --stage <raw>`;
  the scripted game never hits a type-14 brick on Stage A L1: build once with `CRACK_TEST_BONUS=all`, copy
  `build/assets/game/stages/Stage_A.raw`, pass it as `--stage`.
- **Core refactor check:** headless reference pictures before / after (`ctool.sh headless`, levels x seeds x
  `--difficulty`, `--magnet`, `--laser`, frames every 25 around row clears, `CRACK_TEST_BONUS=all`); the Amiga's
  `CG_RUB_WIDE 1` branch only with a headless built by hand with `-DCG_RUB_WIDE=1` (all core files: it changes CgGame).
- **vbcc:** no multiplications (`* 80` became a 3-`mulu` 32 x 32), no indexed loops, many pointers -> own function;
  a 3-D array address costs `muls.w` per index (check off-state before calling); `%` needs a division (not linked).
- **Bench A/B:** a run compares only on the same game path (`frames with all three balls drawn` equal); otherwise
  lost-frame counts of +-8 are noise. A base without a commit: build the ADF with the change undone, `BASE=<adf>`.
- **Low memory / bootblock (#48):** $400 end loop, $410 loading screen, stack $600..$1000; layout in `memmap.h`,
  checked by `boot.s`; bootblock ~40 bytes left. Boot pictures: `vplay` (`.buildtools/vamiga-*/build/vplay`).
- **Stale objects:** `cbuild_obj` compares whole seconds: after a quick revert-and-restore, `sleep 1; touch` the file.
- **Laser:** shots from v 226, rows `(v - 50) >> 3`, bolt columns `(h - 73) >> 3`, `(h - 81) >> 3`; sprite 6 colours 29..31.
- **Timing colours cannot measure the logic** (it often ends in the vertical blank); use the bench's logic line.
- **Pre-PR checks** include `make converted` + `git status converted/` clean; `original.sha256` covers v2 assets too.
- **Push only to an open PR:** `gh pr view <n> --json state` first; René merges without saying so.
- **Build env:** `CRACK_TEST_BONUS` / `CRACK_TEST_LEVEL` must be set for every build command of a run (the bonus row
  stays in `build/assets` until the next build without it). The Kickstart ROM is only in the main checkout.
- **Squash merges:** `git branch -D` after checking `git diff <branch tip> <merge commit>` is empty. **Split commits**
  of a file with mixed changes: `git diff -U1` -> keep some hunks -> `git apply --cached`; build that state alone.
- **iOS touches:** overlays must swallow their touches. Device deploy: `make ios-run DEVICE="iPad (4)" START=menu`.
- **zsh:** an unmatched glob aborts the whole `&&` chain; `${=var}` to split a variable into words.

## Not yet seen / confirmed by René
- The 15 s auto launch (#42) played; #24 gentle restart by hand; Linux arm64 slowness; OS-free boot and the loading
  screen on a real Amiga; the AppImage on a real Linux desktop; #46 on EASY / NORMAL and the demo's 120 s end.

## Exact next step
1. René picks the next v2 item (`TODO.md`, Game): enemies (item 5: maybe remove completely), gameplay idea 55 (EASY
   shows the brick the waiting ball would hit), the Amiga hall of fame save (raw MFM writer, `rawdisk.c`), or more
   frame time (`rub_lists` collecting two steps: catch-up during the rubble, skipping a late rubble drawing).
2. `git switch -c feature/<name> origin/v2`; show a proposal (preview picture for visual work) first, code after OK.
3. Before a PR: `make clean && make build && make test && make check-assets && make converted` (`converted/` clean);
   Amiga drawing / logic changes: `make amiga-bench BASE=origin/v2` (drawing per frame against its limit, logic line).
