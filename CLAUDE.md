# Crack port

Port of René Straub's 1986 Amiga game **Crack** (68000 asm, Arkanoid clone, hero Herby Stone). One portable C core
runs every target: desktop (C + SDL2), iOS (Swift), web (WebAssembly) and a new bare-metal Amiga version. The HTML
pages (`port/web/<page>/`) are the hand-ported reference of the original. Status and next step: `HANDOFF.md`.
Docs (read only the one needed): `docs/C_CORE.md` (core + Amiga), `docs/BUILD.md`, `docs/PROJECT_STRUCTURE.md` (incl.
the asset pipeline), `docs/AMIGA_FRAME_BUDGET.md`, `docs/PRESERVED_BEHAVIOUR.md`, `docs/BALL_MODEL.md`,
`docs/ENEMIES_V2.md`, `docs/LEVELS.md`, `docs/game_analysis.md`, `docs/GAMEPLAY_IMPROVEMENTS.md`; `TODO.md` (top
folder, not in git).

## Working rules
- **Git: no commit / push / PR unless René asks** (give a commit message draft ending with the Co-Authored-By line).
  Releases only when René asks: `make release VERSION=X.Y.Z[-beta.N|-rc.N]` on the Mac (`DRY=1` publishes nothing);
  never push a version tag by hand. Versions come from git tags (`port/scripts/version.sh`).
- **Before pushing a PR branch:** from a clean state `make clean && make build && make test && make check-assets &&
  make converted`, then `git status converted/` clean. Every push to an open PR costs a CI run: no "fix the CI"
  pushes. Generated assets changed on purpose: `port/scripts/check_assets.sh --update-original`, commit
  `tools/assets/original.sha256`.
- **Branches:** `main` = faithful (`v1.0.0`, fixes only, keep `amiga/source/game.s` 1995 behaviour; source vs René's
  observation: follow the observation, note it in `TODO.md`); `v2` = improved, René decides; work on `feature/<name>`
  from `v2`, merged by PR.
- Never hand-edit generated files: `converted/` (edits go to `custom/`), `build/`, the generated Xcode project.
- `_backup/`, `Kickstarts/` git-ignored; never delete anything in `_backup/`. Never commit `port/ios/Local.xcconfig`.
  Keep René's personal data private (recordings in `build/work/play/` hold his hall of fame).
- vAmiga: quit the running instance before opening another ADF. René starts GUI apps himself.
- File changes with Edit/Write (René follows them in VS Code). Reply in English.
- Targeted reads (offset/limit, rg) in large files (`game.s`, `cg_game.c`, `port/amiga/game/*.c`); pipe build / bench
  output through `tail`, read `build/work/bench/summary.txt`. Update `HANDOFF.md` before /clear.

## Architecture
| Layer | Path | Notes |
|---|---|---|
| C core (C99, no libc, no platform calls) | `port/core/cg_*.c/.h` | per screen `cg_game`, `cg_intro2`, `cg_menu`, `cg_info`, `cg_hiscore` (`main` also `cg_coconut`, `cg_intro1`); `cg_flow`, `cg_mixer`, `cg_music`, renderers `cg_*render.c` (320×200/256 `0x00RRGGBB`), `cg_crt` (v2 colour curve), `cg_data` (data checks at load) |
| Host glue | `port/host/` | `embed.py` → `assets.c`, `flow_data.c`, hall of fame / settings JSON, `play_rec.h` (recordings) |
| Desktop | `port/desktop/main.c` | SDL2 (static), 20 ms timer; macOS universal app in a DMG, Linux AppImage + Flatpak (CI) |
| iOS | `port/ios/` | Swift over `port/ios/CrackCore` (`crack.h`), XcodeGen `project.yml` |
| Web | `port/web/app/` | wasi-sdk WebAssembly, JS host loads the C-form assets |
| Amiga | `port/amiga/` | vbcc 68000, own boot block + trackloader, no OS; draws with copper / blitter / sprites itself (`game.c`), not `cg_render.c` |
| Tests | `port/core/test/` | `flow_test.c`, `ios_bridge_test.c` (`make test`), `headless.c`, `emu_compare.py` (68000 vs host) |

Logic changes go into the core (on `main`: the HTML reference first); visual changes into `cg_*render.c` **and** the
Amiga drawing code — separate implementations.

## Amiga essentials (details: `docs/AMIGA_FRAME_BUDGET.md`)
- 320×200 lores, 6 planes EHB, one display buffer, two copper lists. Drawing starts at line 235 (122 lines) or 245
  (112 lines) and must end before the picture; start to start = 313 lines (141,800 cycles).
- Verify every drawing change: `make amiga-bench BASE=HEAD` (needs `Kickstarts/kick13.rom`; `DEMO=1`, `RUBBLE=1`,
  `LASER=1`, `ENEMY=1`, `AIM=1`, `STACK=1`). Logic changes: `emu_compare.py --steps` (the bench can't compare logic).
- vbcc rules in per-frame code: no multiplications / divisions (shifts, `cg_divu16`), pointer loops instead of
  indexed ones, `BWAIT` macro, no call per cell. Do not run two `make amiga-*` at once.

## Preserved behaviour (details: `docs/PRESERVED_BEHAVIOUR.md`; on `main` never break, on `v2` change deliberately)
Fixed 50 Hz steps (all timings in frames), scores stored /10; seeded LCG per screen: the **number and order of
`rnd()` calls** define behaviour and tests; pointer in 1/256 px (`CG_FIX`); EHB shadow plane and the copper colour
slots; kept quirks and deliberate data choices. Never bring the original game's background pictures to v2 (licence).

## Build & run (`make help`; `docs/BUILD.md`)
- `make setup` once (all tools pinned into `.buildtools/`). `make build` · `make test` · `make check-assets` ·
  `make clean` · `make lint`. Per target `<app>-build` / `<app>-run` for `desktop`, `web`, `amiga`, `ios`.
- Desktop: `make desktop-run START=menu|game|demo|hiscore`, `STAGE=A LEVEL=n DIFF=normal REC=1` (record play).
  Amiga: `make amiga-run` (`ADF=`, `THREEBALL=1`). Original without `custom/`: `ORIGINAL=1`.
- Headless: `port/scripts/ctool.sh headless --run --seed 7 --script catch --frames 100,300 --out /tmp/c`.
- Test data: `CRACK_TEST_BONUS=all`, `CRACK_TEST_LEVEL=n|<name>` (`tools/assets/test_levels/`): export for every
  command of the run. Levels: `make level-report`, `make fit-player` (`docs/LEVELS.md`).
- Assets: `amiga/` → `make converted` (by hand) → `converted/` (git) + `custom/` overrides + `art/` (v2) →
  `tools/assets/make_*.py` (every build) → `build/assets/` (`docs/PROJECT_STRUCTURE.md`).
