# Crack – Rust part (the C core for iOS: crack-core, crack-ffi)

Cross-platform port of the 1986 Amiga game *Crack*, ported from the HTML reference port
(`port/web/game/game_demo.html`), which in turn follows the original `game.s`.

* `crack-core` – game logic + software renderer (320x200, Amiga EHB, copper colour changes, colour cycling). No platform code; testable headless.
* `crack-ffi` – C interface (`include/crack.h`) around the screen flow, static library for the iOS app (`make ios-lib` in the project root).
The desktop app is no longer Rust: it is C + SDL2 in `port/desktop` (`make desktop` in the project root); the former `crack-app` (winit + softbuffer + cpal) was removed on 2026-12-05.

The screens, the flow and the mixer are the C core (`port/core`); `crack-core` compiles it (`build.rs`) and wraps it
(`flow.rs`, `mixer.rs`) for `crack-ffi` and the tests.

## Build and test
    cd port/rust
    cargo test --release
    cargo build -p crack-ffi --release     # or make ios-lib in the project root

## Headless test
    cargo run -p crack-core --release --example headless -- --seed 7 --frames 100,300 --out /tmp/crack
writes PNGs of the chosen frames (`--demo` = demo mode, no input); `--screen intro1|intro2 [--click F]` dumps intro frames (hires, 712x284 / 640x230), `--screen menu|hiscore [--score N] [--events ...]` menu / hall of fame frames with scripted input. `cargo test -p crack-core` runs the flow tests.

Assets are embedded from `port/assets/game`, `port/assets/intro1|2`, `port/assets/menu` and `port/assets/hiscore` at compile time.
