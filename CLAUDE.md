# Crack port

Port of René Straub's 1986 Amiga game **Crack** (68000 asm, Arkanoid clone, hero Herby Stone) to macOS/iOS. Routes so far: faithful HTML/JS ports (reference, compared against vAmiga) and a Rust port (`port/rust/`, macOS/Linux/Windows).

Read `docs/PROJECT_STATE.md` first (goal, folder layout, rebuild commands, conventions), then `docs/TODO.md`, `docs/RUST_PORT.md` and `docs/game_analysis.md`. Which files are original, converted, generated or new: `docs/PROJECT_STRUCTURE.md`. Newer topic notes (they supersede older parts of PROJECT_STATE.md): `docs/BONUS_STATUS.md` (all bonuses 9-17), `docs/COCONUT_GAME.md`, `docs/VAMIGA_SETUP.md` (emulator comparison, parked), `docs/GAMEPLAY_IMPROVEMENTS.md` (ideas for later, nothing to implement now).

## Working rules
- Faithful first: keep the original behaviour (source `amiga/source/game.s`, 1995 state with debug leftovers; the shipped ADF may differ) unless René asks otherwise. When source and René's observation disagree, follow the observation and note the open question in `docs/TODO.md`.
- **Git: do not commit or push unless René asks.** Otherwise give a commit message draft (end it with the Co-Authored-By / Claude-Session lines of the session).
- `_backup/` and `Kickstarts/` are git-ignored; never delete anything in `_backup/`.
- Generated files are never edited by hand: `port/assets/` (change the generators `port/tools/assets/make_*.py`) and `build/` (git-ignored; HTML page sources are `port/web/<page>/*.html`, built by `port/tools/web/build_web.py`). Then rebuild.
- René reports by screenshot or from memory; his memory of the original is not always reliable, check the source. Reply in English (René writes English; German is fine if he does).

## Build / run
Full instructions (install, build, run, test, troubleshooting): `docs/BUILD.md`.
- HTML pages (need http, not file://): `make web` (regenerates changed assets and builds `build/web` via `port/scripts/web.sh`, Python env in `.tools/venv`, serves `build/web/` on :8000 and opens the flow; `START=game` for the game page, `make web-build` / `make web-rebuild` without server), or by hand `python3 -m http.server -d build/web`, then `http://localhost:8000/` or `/game/game_demo.html?stage=A&level=1&seed=7`.
- After changing a page source or a generator: `make web-build` (`make assets` = only `port/assets`). By hand see PROJECT_STATE.md "Rebuild the web pages".
- Build output: `build/web`, `build/macos|linux|windows`, `build/ios`, temporary files in `build/work` (Cargo: `build/work/cargo`, set in `port/rust/.cargo/config.toml`). `make clean` deletes `build/`.
- Desktop app: `make desktop START=menu` or `port/scripts/desktop.sh --run --stage A --level 1` (C `port/desktop/main.c` on SDL2 built from source into `.tools/` by `port/scripts/sdl.sh`, no Homebrew; starts with the intros, `--start menu|game|demo|hiscore|coconut` skips them). The old Rust front end `crack-app` was removed. Headless PNG dump: `cargo run -p crack-core --release --example headless -- --seed 7 --frames 100,300 --out /tmp/crack`. Rust assets are embedded from `port/assets/game`; rebuild after regenerating them.
- Build automation: `make setup` once (Xcode check, pinned Rust from `port/rust/rust-toolchain.toml` incl. iOS targets, XcodeGen in `.tools/`, iOS simulator), `make test` (all Rust tests + C header check), `make ios-lib` (`build/ios/CrackCore.xcframework` from `port/rust/crack-ffi`), `make ios-sim` (simulator build, no signing), `make ios-run START=demo` (build + launch in the simulator; Xcode 27 shows it in DeviceHub). The iOS project is `port/ios/project.yml` (XcodeGen), never edit the generated `port/ios/Crack.xcodeproj`. The scripts live in `port/scripts/`; the later GitHub workflow calls the same make targets.
- The screens' logic is the C core `port/core/cg_game.c` and `cg_intro1/cg_intro2/cg_menu/cg_hiscore/cg_coconut.c` (+ the software renderers `cg_*render.c`); the game screen, a function-by-function port of `port/web/game/game_demo.html`; the Amiga version and the Rust apps (`port/rust/crack-core/src/game.rs` wraps it) run it. When the HTML game logic changes, port the change to `cg_game.c` and rerun the pixel comparison against HTML: `port/rust/tools/README.md`.

## Current test setup
- All stages/levels are the original ADF data (the Stage A bonus test patch is off since 2026-11-21). For bonus tests, generate with `CRACK_TEST_BONUS=all make web-build` (lowest brick row of Stage A level 1 = bonus types 9..17 in columns 1..9) or `CRACK_TEST_BONUS="5:13"` (single brick), then rebuild Rust; `make web-build` without the variable afterwards.
- Game keys: Esc end, Space pause, Enter/click launch (and fire with the laser), E/N paddle size, 0-5 size, D lose life, K enemy hole, L door, S sound, R restart, C cheat (X next, Y/Z previous level), HTML only: P freeze, Right step, M mouse mode.

## Headless testing (HTML)
Playwright + Chrome: `make web-build`, serve `build/web`, open `game/game_demo.html?seed=N&coconut=0`, set `paused=true`, drive with `step()`; page code is a classic script, so globals (`gx`, `setRaw`, `btn`, ...) are reachable from `page.evaluate`. Example: `port/rust/tools/compare_game.py`.

## Status in one paragraph
Main game, intros, menu, hall of fame, demo mode, coconut game, all falling bonuses 9-17 and the enemies work in the HTML port; the desktop app (C + SDL2 since 2026-12-05, `port/desktop`) and the iOS app (Swift over Rust `crack-ffi`) run all screens, the flow, the music and the mixer on the C core (since 2026-12-05; flow intro 1 -> intro 2 -> menu -> game -> hall of fame -> menu; idle menu: demo mode and hall of fame in turns; coconut game every 3rd level change / menu key C). iOS: the Swift app in `port/ios/` runs in the simulator (picture, touch, keyboard, sound + music via the shared Rust mixer, on-screen Esc/pause). Open: compare bonuses/level change with vAmiga (parked, mouse input to vAmigaImgui does not work under Xvfb), enemy colours (source vs ADF, see TODO), more Rust screens, CI workflow `.github/workflows/rust.yml` (must be added by hand), iOS front end.
