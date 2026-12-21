# Handoff (2026-12-21: iPad touch (#53); audio: quieter, softer stereo, effects placed by position, Amiga BSS to $7E000 (#54); Linux desktop app in CI (#55); Actions budget used up)

Per-PR detail of v2: the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section), the done log in
`docs/TODO.md`; earlier long forms of this file in git (`git show 790c9b5:HANDOFF.md` for #48-#52, `git show f331bc1:HANDOFF.md`,
`git show 04ee97b:HANDOFF.md` for #35-#47).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** = improved version; PRs #1-#55 merged (squash).
  New work on `feature/<name>` from `v2`, one PR per branch with base `v2` (no stacked PRs). `stash@{0}` (`feature/music-fade`)
  is old. Merged, not yet deleted: `feature/audio-stereo` (local + origin), `feature/linux-build` (local).
  **Docs commits after a squash merge:** the #54 docs commit (`0690cbb`) was pushed after the squash and never reached
  `v2`; it was restored in the docs commit after #55. Push docs commits before René merges, or commit them on `v2`.
- **GitHub Actions budget used up (René 2026-12-21, private repo):** about 40 runs on 2026-12-20/21 (each PR + again on
  the merge into `v2`; macOS counts 10×). Since 2026-12-21: docs-only PRs start no run, a merge into `v2` only when it changes a tool script or `build.yml` (cache keys). Proposed cuts and the public-repo
  alternative (needs a history cleanup: René's 1995 address in the source headers, AmigaOS files in old `disk9/`,
  `disk10/`, commit emails): `docs/TODO.md`, Build and tools. Nothing decided, nothing changed.
- **#55 Linux desktop app** (merged): built in a Debian 12 container in CI (glibc 2.34 needed, runs on Debian 12+, Fedora,
  Ubuntu 22.04+), start test (demo 10 s, SDL dummy drivers) on Debian 12 / Fedora / Ubuntu 24.04 passed; the tarball goes
  into releases. Not yet started on a real Linux desktop. Fix found by it: `ios_bridge_test.c` used `strdup` (not C99).
- **#54 audio** (merged; `feature/audio-stereo`, commit `7b93ab9`):
  - Shared mixer `port/core/cg_mixer.c` (desktop, iOS, web; not the Amiga): `MASTER_GAIN 0.2f` (≈ −14 dB; −10 dB was still
    too loud on the iPad); Paula sides 75 / 25 (`SIDE_NEAR`, `place()`), music in `music_frame` the same; voices carry `pl` / `pr`.
  - `CgSound.pan` (`cg_game.h`): 0 = left .. 256 = right, −1 = the channel's side. `cg_game.c sfx_at(g, snd, frames, chan,
    period, x)` replaces `sfx` / `sfx_period`; x = `BALL_MID` (wall, paddle hit), `COL_MID(col)` (brick, rubble), `PAD_MID`
    (shot, bonus caught, explosion), enemy `2*h-121` (plopp). Channels unchanged (restart rule kept). `cg_intro2.c` hammer: −1.
  - Amiga memory: BSS limit **$7E000** (`MEM_BSS_TOP` in `memmap.h`, checked by `check_memmap.py`, printed by `amiga.sh`),
    `MEM_G_RUB` $7E000, `TIMING` $7FF00, HITEST list $7E800 (`main.c`, `test_hiscore.py`). `test_hiscore.py` links `rubble.o`.
  - Verified: `make test` (79,303 + 39 checks), `make amiga-build` (code + data `$1000..$15FDC`, BSS `$78000..$7BF08`,
    8,440 bytes free), desktop + web build clean, `RUBBLE=1 make amiga-bench` (17,088 frames: drawing median 59.9, 95 % 81.7,
    99 % 92.7, max 225.7, 0.10 % over 112; whole frame max 380, 0.05 % over 313; no base comparison, no drawing change),
    `test_hiscore.py --frames 400` reaches the name entry.
  - **Not heard yet:** the gain on the iPad, the stereo by ear on any target.
- **#53 iPad touch** (merged): pad over the score panel, gain from the play field width (`ipadSweep`), the paddle finger holds
  the launch while the ball waits. René to confirm on the iPad (`docs/TODO.md`, iOS app).

## Key technical findings (verified, do not re-investigate)
- **Audio levels:** before #54 effects were 0.6 × full scale each, music 0.5 per Paula channel (two per side → 1.0): the mix
  sat at 0 dBFS with full-range 8-bit samples. The Tarzan cry in intro 2 is part of song A (music), not an effect: it is only
  softened, not placed. Effects channels (original): paddle / brick / explosion 0, wall 1, plopp 2, shot 3.
- **Flow trace** (`port/core/test/flow_trace.c`) hashes the audio but compares native vs WASM at run time: mixer changes need
  no golden file update.
- **Amiga memory:** above the BSS only `MEM_G_RUB` ($7E000..$7E600, game), the HITEST list (test only) and `TIMING` ($7FF00,
  24 bytes). The boot code loads into OS-allocated memory and copies down to $1000 before `start.s` clears the BSS, so
  $7BF00..$80000 has no boot use. Packed loads read just below `$78000`. Only 512 KB chip RAM (`$0..$7FFFF`) is guaranteed.
  Phases (before 2026-12-20): intro 1 89 % used, intro 2 88 %, menu 65 %, hall of fame 85 %, game 77 % (`memmap.txt`).
- **Music file:** 104.7 of 106 KB samples are played by the two songs; stripping the player code or song A needs an offset
  remapper: not worth it.
- **vbcc:** no `/17` (`__divu` link error): use `(c*241)>>12`; `(void)x;` gives warning 153 ("statement has no effect").
  No multiplications / indexed loops in drawing code (CLAUDE.md cost model).
- **Blitter bob clipping:** mask a row's last word (`BLTALWM`; right cut `0xffff << s`); left clip from word −1 with
  `BLTAFWM = (1<<s)-1`.
- **Amiga bench** (2026-12-20, HARD, 20,000 frames): two balls median 59.8 / 95 % 81.5 / 99 % 95.0 / max 235.7, 0.12 % over 112.
  Figures before 2026-12-20 are too low at 95 % / 99 % (stamps overwritten); for a base comparison put the new
  `bench_publish` into the base. vbench runs in warp (snapshots every ~17 frames); real frames: `VPLAY_REALTIME=1 vplay`.
- **vAmiga mouse:** each host event adds `delta × VELOCITY/100` at once; > 127 counts per frame wrap (8 bits). `amiga_run.sh`
  sets velocity 66 (`MOUSEVEL`). Guessing the direction was rejected (flips real fast turns).
- **Menu copper (Amiga):** colours 13 / 27 carry the side gradients; free for sprites: 20, 30, 31. Sprite position
  `h = x + 129`, `v = y + $2C`. Checking the menu without René: `vplay "600:click,1000:click,2200:click"` → menu by ~2850.
- **Dead ends:** `port/amiga/test/profile_game.py` no longer links (helper name collisions); `test_intros.py` hangs in intro
  1's fade out; `ctool.sh` may not rebuild after `git stash` (touch the source); vbench `VBENCH_CLICK` does not reliably reach
  a game.

## Not yet seen / confirmed by René
- #54: gain on the iPad, stereo / effect placement by ear (headphones: wall hit follows the ball).
- #55: the Linux app on a real Linux desktop (window, sound, resize).
- #53 iPad touch; #52 in vAmiga (pointer speed, STAGE clicks, spacing) and the iOS STAGE tap area; #51 low-ball slowdown.
- Key T mouse display; the hammer pointer and the falling bonus (#45-#47) on a real Amiga; older items in `docs/TODO.md`.

## Exact next step
1. René decides on GitHub Actions (budget used up): the last cut in `docs/TODO.md` (Build and tools: macOS job only on tags / by
   hand; docs skip and merge runs done) and / or making the repo public after the history cleanup
   (option A `git filter-repo` or B a separate public repo). Docs-only pushes are free since the `paths-ignore` change.
2. René listens to #54 (merged): `make ios-run DEVICE=1` (iPad, low volume) and `make desktop-run START=game`
   (headphones). Tune in `port/core/cg_mixer.c`: `MASTER_GAIN` (0.13 / 0.1 quieter, 0.45 louder), `SIDE_NEAR` (0.65
   narrower, 0.85 wider), on a new `feature/` branch.
3. Then René picks the next item (`docs/GAMEPLAY_IMPROVEMENTS.md`; open list in `docs/TODO.md`, e.g. the auto bonus paddle
   glide, the hall of fame name entry drawing error, laser bonus improvements). `git switch -c feature/<name> origin/v2`,
   show a proposal first, code only after René's OK.
4. Any Amiga game drawing change: `make amiga-bench BASE=HEAD` before committing.
