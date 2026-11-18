# Rust core vs HTML port: pixel comparison

Same seed, same scripted input (pointer moves, launch click), frame by frame; the PNG/RGBA dumps are compared pixel by pixel.
Needs python3, playwright (+ Chrome), pillow, numpy and a built `headless` example.

    F=$(seq -s, 0 5 1000)
    python3 rust/tools/compare_js_dump.py $F 11 /tmp/js "&stage=C&level=5"      # edit the web path inside the script
    cargo run -p crack-core --release --example headless -- --seed 11 --stage C --level 5 --frames $F --out /tmp/rust
    python3 rust/tools/compare_diff.py $F                                        # prints frames with differing pixels

Result (2026-11-18): stage A L1 (every 7th frame to 1085), stage C L5, F L12, K L20 (every 5th frame to 1000): 0 differing pixels
until the game over; after the black screen Rust restarts the game by design (the HTML page stays black).

## Intros
`compare_intro.py` does both sides itself (HTML page driven by `tick()` in Chrome, Rust headless dumps, diff); run from the project root:

    python3 rust/tools/compare_intro.py intro1 0:760:2
    python3 rust/tools/compare_intro.py intro2 0:10620:20
    python3 rust/tools/compare_intro.py intro2 1490:1560:1 --click 1500

Result (2026-11-18): 0 differing pixels in all runs (see docs/RUST_PORT.md).
