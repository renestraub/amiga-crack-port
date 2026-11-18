# Crack – native Rust port (macOS, Linux, Windows)

Cross-platform port of the 1986 Amiga game *Crack*, ported from the HTML reference port
(`tools/game_anim_template.html`), which in turn follows the original `game.s`.

* `crack-core` – game logic + software renderer (320x200, Amiga EHB, copper colour changes, colour cycling). No platform code; testable headless.
* `crack-app` – window (winit + softbuffer) and audio (cpal, Paula-like 4 channels). Binary name: `crack`.

Scope: intro 1, intro 2 (with music) and the main game screen (ball, bricks, paddle, all bonuses 9-17, power tower, level change, lives, score); the app runs intro 1 -> intro 2 -> game. Menu, hall of fame and the coconut game are not ported yet.

## Build and run
    cd rust
    cargo run -p crack --release -- --stage A --level 1
Linux needs `libasound2-dev` (audio), and X11/Wayland dev libs are usually present. Build without audio: `--no-default-features`.

Options: `--start intro1|intro2|game` (default intro1) `--stage A..O --level 1..32 --pic 1..8 --seed N --cheat --mute`
Intros: click skips intro 1 (also Esc/Space/Enter); a click in intro 2 fades it out.
Keys: mouse = paddle, click/Enter = launch, Space pause, Esc quit, R restart, S sound, E/N paddle size, 0-5 size, D lose life, L door, C cheat (X/Y next/previous level).

## Headless test
    cargo run -p crack-core --release --example headless -- --seed 7 --frames 100,300 --out /tmp/crack
writes PNGs of the chosen frames; `--screen intro1|intro2 [--click F]` dumps intro frames (hires, 712x284 / 640x230).

Assets are embedded from `web/game/assets` at compile time.
