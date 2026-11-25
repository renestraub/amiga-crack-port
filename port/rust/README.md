# Crack – native Rust port (macOS, Linux, Windows)

Cross-platform port of the 1986 Amiga game *Crack*, ported from the HTML reference port
(`port/templates/game_anim_template.html`), which in turn follows the original `game.s`.

* `crack-core` – game logic + software renderer (320x200, Amiga EHB, copper colour changes, colour cycling). No platform code; testable headless.
* `crack-ffi` – C interface (`include/crack.h`) around the screen flow, static library for the iOS app (`make ios-lib` in the project root).
* `crack-app` – window (winit + softbuffer) and audio (cpal, Paula-like 4 channels). Binary name: `crack`.

Scope: intro 1, intro 2 (with music), main menu, hall of fame (with name entry, saved to a file) and the main game screen (ball, bricks, paddle, all bonuses 9-17, power tower, level change, lives, score); the app runs intro 1 -> intro 2 -> menu -> game -> hall of fame -> menu; an idle menu (30 s) shows the demo mode and the hall of fame in turns. All 15 stages x 32 levels (original data). Coconut game and the level editor are not ported yet.

## Build and run
    cd port/rust
    cargo run -p crack --release -- --stage A --level 1
Linux needs `libasound2-dev` (audio), and X11/Wayland dev libs are usually present. Build without audio: `--no-default-features`.

Options: `--start intro1|intro2|menu|game|demo|hiscore` (default intro1) `--stage A..O --level 1..32 --pic 1..8 --seed N --cheat --mute --resethi` (resethi = back to the original hall of fame)
Intros: click skips intro 1 (also Esc/Space/Enter); a click in intro 2 fades it out.
Menu: pointer + click, Up/Down + Enter, **H** or Space = hall of fame, right/left button held on STAGE = next/previous stage, Esc = quit the program. Demo (after 30 s idle): any mouse button, Enter or Esc ends it.
Hall of fame: mouse/wheel/arrows/PgUp/PgDn/Home/End scroll, H hidden credits, Esc back to the menu; after a game a qualifying score asks for a name (8 chars, Backspace, Enter).
Game keys: mouse = paddle, click/Enter = launch, Space pause, Esc end the game (-> hall of fame), R restart, S sound, E/N paddle size, 0-5 size, D lose life, L door, C cheat (X/Y next/previous level).

## Headless test
    cargo run -p crack-core --release --example headless -- --seed 7 --frames 100,300 --out /tmp/crack
writes PNGs of the chosen frames (`--demo` = demo mode, no input); `--screen intro1|intro2 [--click F]` dumps intro frames (hires, 712x284 / 640x230), `--screen menu|hiscore [--score N] [--events ...]` menu / hall of fame frames with scripted input. `cargo test -p crack-core` runs the flow tests.

Assets are embedded from `port/web/game/assets`, `port/web/intro1|2/assets`, `port/web/menu/assets` and `port/web/hiscore/assets` at compile time.
