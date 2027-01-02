# Workflow: checks, pull requests, releases

Moved from `CLAUDE.md` (2027-01-02), which keeps the rules that must never be missed.

## Which check for which change
| Change | Do | Check |
|---|---|---|
| game logic | in the core `port/core/cg_*.c` (on `main` the HTML reference first) | `make test`; 68000 speed and same result: `emu_compare.py --steps` (the bench cannot compare logic) |
| what is drawn | `cg_*render.c` **and** the Amiga drawing code `port/amiga/game/*.c`: separate implementations | headless pictures; Amiga: next row |
| Amiga drawing | rules for vbcc code: `AMIGA_FRAME_BUDGET.md` | `make amiga-bench BASE=HEAD`, also with `DEMO=1`, `RUBBLE=1`, `LASER=1`, `ENEMY=1`, `AIM=1`, `STACK=1`; needs `Kickstarts/kick13.rom` |
| assets, on purpose | `custom/` or `art/`, never `converted/` | `port/scripts/check_assets.sh --update-original`, commit `tools/assets/original.sha256` |
| levels | `LEVELS.md` | `make level-report`, `make fit-player` |

Pipe build / bench output through `tail`; the bench's result is in `build/work/bench/summary.txt` and `report.txt`.

## Before pushing a PR branch
Every push to an open PR costs a CI run: no "fix the CI" pushes.
1. Back up René's recordings: copy `build/work/play/` to `_backup/` (`make clean` deletes `build/`).
2. From a clean state: `make clean && make build && make test && make check-assets && make converted`.
3. `git status converted/` is clean.
4. `make lint` is clean (findings: `build/work/lint/cppcheck.txt`) and the build log has no compiler warning.
5. Commit message ends with the Co-Authored-By line; the PR's base is `v2`.
6. After the push: read the PR's CI log for `warning:` (GCC on Linux reports more than the Mac's clang).

## Branches
- `main` = faithful (`v1.0.0`), fixes only: keep the 1995 behaviour of `amiga/source/game.s`. Where the source and René's
  observation differ, follow the observation and note it in `TODO.md`.
- `v2` = improved, René decides. Work on `feature/<name>` from `v2`, merged by PR. More: `BUILD.md` "Branches".

## Releases
Only when René asks, on the Mac: `make release VERSION=X.Y.Z[-beta.N|-rc.N]` (`DRY=1` publishes nothing). Never push a
version tag by hand; versions come from git tags (`port/scripts/version.sh`). Details: `BUILD.md` "Making a release".
