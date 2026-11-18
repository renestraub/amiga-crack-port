# Rust port (macOS, Linux, Windows) - state, 2026-11-18

Code: `rust/` (Cargo workspace). Build/run: `cd rust && cargo run -p crack --release -- --stage A --level 1` (options `--stage --level --pic --seed --cheat --mute`, keys in `rust/README.md`).
Needs a native toolchain (René's first install was Intel and failed with "bad CPU type"; reinstall rustup natively, `rustc -vV` must show aarch64-apple-darwin).

## Structure
- `rust/crack-core`: platform-independent game logic + software renderer (320x200 index buffer, bit 5 = EHB half-bright shadow, copper colour changes per scanline from `frame_data.json`, colour cycling c1/c2, fades). `assets.rs` embeds everything from `web/game/assets` with `include_bytes!` (so the binary is self-contained; rebuild after regenerating assets). `game.rs` is a function-by-function port of `tools/game_anim_template.html` (same names: checkBlock2, checkBall, moveBall, startReady, catchBonus, compose, ...). Sound requests are returned as events (`take_sounds()`), the core makes no noise itself.
- `rust/crack-app`: binary `crack`: winit 0.30 window + softbuffer (software blit, integer-ish scaling with letterbox), 50 Hz fixed step loop, cpal audio (Paula-like 4 channels, 0/3 left, 1/2 right, cut after N frames; feature `audio`, default on; silent when no device).
- `rust/crack-core/examples/headless.rs`: scripted run, PNG dumps (`--seed --stage --level --frames a,b,c --out prefix`).
- `rust/tools/`: pixel comparison against the HTML port (see `rust/tools/README.md`).
- Release profile tuned for size (opt-level "s", lto thin, strip, 1 codegen unit); set opt-level back to 3 if it feels slow.

## Scope
Main game screen: ball (incl. two balls), bricks (all types), paddle (6 sizes, second paddle, reverse), bonuses 9-17, laser, power tower, score/HUD/lives/extra lives, level change (fanfare, fade, slide-out, flash), game over, ESC fade, pause, cheat keys. NOT ported: intros 1/2, menu, hall of fame, coconut game, enemies (`DoLoch`), demo mode (Auto paddle demo), flow between screens. After game over the Rust game restarts at once (the HTML page stays black, the flow controller is missing).

## Verification (2026-11-18)
Same seed + same scripted input (pointer moves, launch click) in the HTML port (headless Chrome, `paused=true` + `step()`) and the Rust core; frames compared pixel by pixel: stage A L1 (every 7th frame to 1085, includes a death, game over, fade, black), stage C L5, F L12, K L20 (every 5th frame to 1000): 0 differing pixels until the game-over restart. Found and fixed one difference (`set_raw` composes immediately, like `setRaw` in the HTML). Only the scripted scenes are covered (bonuses/two balls/laser are not exercised by that script). Audio and the macOS window were not tested by Claude (cloud Linux only: window under Xvfb ran, no audio device).
Random numbers: both sides use the same LCG (`seed*1664525+1013904223`, top 8 bits) and consume it in the same places (incl. the `demoRnd` call in `startReady`).

## Next steps
Compare a scripted run that catches bonuses (two balls, hold, 17) and the level change/slide-out; port intro 1/2, menu, hall of fame and the coconut game as further screens (or load them as web content); CI workflow `.github/workflows/rust.yml` (macOS/Linux/Windows matrix: `cargo build --release`, headless smoke test) still has to be added by hand (the file could not be written from the Claude session, it is a protected path); later iOS (same core, different front end).
