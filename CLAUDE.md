# Crack port

Port of René Straub's 1986 Amiga game **Crack** (68000 asm, Arkanoid clone, hero Herby Stone). One portable C core
runs every target: desktop (C + SDL2), iOS (Swift), web (WebAssembly) and a new bare-metal Amiga version.
This file is an index: read only the doc the task needs. Status and next step: `HANDOFF.md`.

## Rules (always)
- **No commit / push / PR unless René asks**; give a commit message draft. Releases only when René asks.
- **Before a push:** the checklist in `docs/WORKFLOW.md`. `make clean` deletes René's recordings (`build/work/play/`):
  copy them to `_backup/` first.
- `main` = faithful, fixes only; `v2` = improved. Work on `feature/<name>` from `v2`, merged by PR.
- Never hand-edit generated files: `converted/` (edits go to `custom/`), `build/`, the generated Xcode project.
- Never delete anything in `_backup/`. Never commit `_backup/`, `Kickstarts/`, `port/ios/Local.xcconfig`. Keep René's
  personal data private (the recordings hold the hall of fame).
- Never bring the original game's background pictures to v2 (licence).
- Do not run two `make amiga-*` at once; quit the running vAmiga before opening another ADF. René starts GUI apps.
- File changes with Edit/Write (René follows them in VS Code). Reply in English. Update `HANDOFF.md` before /clear.
- Large files (`game.s`, `cg_game.c`, `port/amiga/game/*.c`): targeted reads (offset/limit, rg).

## Code
- Logic: `port/core/cg_*.c` (C99, no libc, no platform calls); on `main` the HTML reference `port/web/<page>/` first.
- Drawing: `cg_*render.c` **and** the Amiga's own `port/amiga/game/*.c`, two separate implementations.
- 50 Hz steps; the **number and order of `rnd()` calls** define behaviour and tests.
- Hosts: `port/host/`, `port/desktop/`, `port/ios/`, `port/web/app/`. Tests: `port/core/test/`.

## Commands
`make help` · `make setup` (once) · `make build` · `make test` · `make check-assets` · `make lint` ·
`<app>-build` / `<app>-run` for `desktop`, `web`, `amiga`, `ios` · `make amiga-bench BASE=HEAD` (every drawing change)

## Docs
- `docs/WORKFLOW.md`: which check for which change, PR checklist, releases
- `docs/BUILD.md`: building, running, options, signing, bench usage, troubleshooting
- `docs/PROJECT_STRUCTURE.md`: folders, architecture table, asset pipeline, run / test options (long form)
- `docs/C_CORE.md`: the core and the Amiga version in depth (screens, memory, loader, music)
- `docs/AMIGA_FRAME_BUDGET.md`: read before changing Amiga drawing: raster budget, vbcc rules, measurements
- `docs/PRESERVED_BEHAVIOUR.md`: read before changing game behaviour: never break on `main`, on `v2` only deliberately
- `docs/BALL_MODEL.md`, `docs/ENEMIES_V2.md`, `docs/LEVELS.md`: v2 ball, enemies, levels (bot, recordings)
- `docs/game_analysis.md`, `docs/GAMEPLAY_IMPROVEMENTS.md`: the original's analysis, the list of v2 improvements
- `TODO.md` (top folder, not in git): open items and the done log
