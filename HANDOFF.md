# Handoff (2026-12-29: code review 2026-12-28 done (#103 merged), L20 + make lint in a PR; next: René merges, then a v2 item)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (release flow and earlier findings: `17e4e81`).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `e0ea527` (#103). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2` (squash merge). **No commit / push / PR without René's
  OK.** Before a push: the full check sequence of CLAUDE.md; a branch whose PR is merged gets a new branch.
- **Open PR** `feature/code-review-l20` (from `e0ea527`): L20 = `port/core/cg_data.c` (every count-led data format
  checked once against its section's length; hosts in `cg_flow_init`, the Amiga after each block load; the Amiga
  game's 80 event slots were unbounded), `make lint` (`port/scripts/lint.sh`; tools pinned by `lint_tools.sh`, run by
  `make setup` outside CI; not in CI), three small lint fixes (grep -q pipes, a dead line). Status and the sorted
  first lint run (42 reports left: nits and false positives): `docs/CODE_REVIEW_2026-12-28.md`. Verified: clean
  check sequence, `make amiga-bench BASE=HEAD` identical, `make amiga-faulttest` passed, normal disk 40,000 frames idle.
- Local `feature/code-review` and `feature/code-review-2` are superseded (#102, #103 merged): delete them.
- Released 2026-12-27: `v2.0.0-beta.1` (release flow: `docs/BUILD.md` "Making a release", `make release`).

## Key technical findings (verified, do not re-investigate)
- **`__divs` (`port/amiga/runtime.s`) has a `divu.w` fast path** (divisor and quotient fit 16 bits): ~270 cycles with
  the call, not ~1,000. A shift-and-subtract loop is *slower* on the 68000 (variable shifts). For per-frame code with
  known operand ranges: `cg_divu16` (vbcc inline asm, `__reg("d0")`, `= "\tdivu.w\td1,d0"`; vbcc predefines
  `__VBCC__` and `__M68000`, not `__M68000__`). Rule reworded in CLAUDE.md.
- **Logic cost:** `emu_compare.py --steps` (deterministic 68000 cycles per `cg_step`). It reads `build/assets` as they
  are: with `CRACK_TEST_LEVEL=...` run `port/scripts/web.sh --assets` first, and again without it afterwards.
  **`make amiga-bench` cannot compare logic changes**: the Amiga game starts from timing, another build plays another
  game (frame counts per ball number differ). For rare frames: `port/amiga/test/profile_game.py`.
- **Amiga stack** ($600..$1000, filled with $A5A5A5A5 by boot.s): at most 1,022 of 2,560 bytes (menu); game 816.
  Measured with a scratch copy of `vbench.cpp` scanning after `v.halt()` (guide A10). vbcc prints `; stacksize=N`
  per function in `build/work/amiga/*.s`.
- vbcc `-warn=-1` works: ~11,000 lines, mostly notes 166 / 306 / 307 / 81 / 167 (count by number).
- Do not run two `make amiga-*` at once: both relink `.buildtools/amiga` tools (`ln: File exists`).
- zsh does not word-split `$VAR` in commands: put flag lists into a bash script (`"${a[@]}"`); `rg` is not on the
  PATH of bash scripts (use `grep -E`). `ctool.sh headless` needs `--run`, writes `<out>_<frame>.png`.
- Hall of fame list shows 5 digits + '0': stored scores above 99,999 (999,990 points) wrap; the HUD 6 + '0'
  (TODO.md "Score field widths").
- Earlier findings (GitHub runners, Xcode 26, iOS upload, Bash 3.2, enemy profiling): `git show 17e4e81:HANDOFF.md`.

## Exact next step
1. Look at the open PR's CI (`gh pr checks`); René merges. Then `git switch v2 && git pull`, delete the local
   `feature/code-review`, `feature/code-review-2`, `feature/code-review-l20`.
2. Then René picks: the remaining lint reports (accept with inline suppressions or fix: list in
   `docs/CODE_REVIEW_2026-12-28.md` "make lint, first run"), or a v2 item from `TODO.md` "Open" (levels check,
   TestFlight testers, score field widths).
