//! Headless run for tests: scripted input, PNG dumps of chosen frames.
//! cargo run -p crack-core --release --example headless -- --seed 7 --frames 100,300 --out /tmp/rust
//! Demo mode: `--demo` (no scripted input).
//! Intros: `--screen intro1|intro2 [--click F]` (hires PNGs: 712x284 / 640x230; click = mouse button at frame F).
//! Menu / hall of fame: `--screen menu|hiscore [--score N] [--events "f:action:args,..."]` (see `screen()` below;
//! the same event strings drive the HTML page in `rust/tools/compare_screen.py`).
use crack_core::assets::{Assets, HiscoreAssets, Intro1Assets, Intro2Assets, MenuAssets};
use crack_core::hiscore::{self, HiKey, Hiscore};
use crack_core::menu::{self, Button, Menu, MenuKey};
use crack_core::{intro1, intro2};
use crack_core::{Game, Options, H, W};
use std::sync::Arc;

fn write_png(path: &str, px: &[u32]) {
    write_png_sized(path, px, W, H)
}

fn write_png_sized(path: &str, px: &[u32], w: usize, h: usize) {
    let file = std::fs::File::create(path).unwrap();
    let mut enc = png::Encoder::new(std::io::BufWriter::new(file), w as u32, h as u32);
    enc.set_color(png::ColorType::Rgb);
    enc.set_depth(png::BitDepth::Eight);
    let mut w = enc.write_header().unwrap();
    let mut data = Vec::with_capacity(W * H * 3);
    for &p in px {
        data.extend_from_slice(&[(p >> 16) as u8, (p >> 8) as u8, p as u8]);
    }
    w.write_image_data(&data).unwrap();
}

fn main() {
    let mut opt = Options::default();
    let mut frames: Vec<u64> = vec![100];
    let mut out = String::from("/tmp/crack");
    let mut script = String::from("basic");
    let mut screen = String::from("game");
    let mut click = u64::MAX;
    let mut events = String::new();
    let mut score: i64 = -1;
    let mut next = u64::MAX; // frame: cheat on + next level (key X)
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        match a.as_str() {
            "--seed" => opt.seed = args.next().unwrap().parse().unwrap(),
            "--stage" => opt.stage = args.next().unwrap().chars().next().unwrap(),
            "--level" => opt.level = args.next().unwrap().parse().unwrap(),
            "--frames" => frames = args.next().unwrap().split(',').map(|s| s.parse().unwrap()).collect(),
            "--out" => out = args.next().unwrap(),
            "--script" => script = args.next().unwrap(),
            "--demo" => opt.demo = true,
            "--next" => next = args.next().unwrap().parse().unwrap(),
            "--screen" => screen = args.next().unwrap(),
            "--click" => click = args.next().unwrap().parse().unwrap(),
            "--events" => events = args.next().unwrap(),
            "--score" => score = args.next().unwrap().parse().unwrap(),
            _ => {}
        }
    }
    if screen == "menu" || screen == "hiscore" {
        return self::screen(&screen, &frames, &out, &events, score);
    }
    if screen != "game" {
        return intro(&screen, &frames, &out, click);
    }
    let opt_demo = opt.demo;
    let mut g = Game::new(Arc::new(Assets::load()), opt);
    let mut fb = vec![0u32; W * H];
    let last = *frames.iter().max().unwrap();
    for f in 0..=last {
        // scripted input (identical to tools/headless_compare.py)
        match (if opt_demo { "none" } else { script.as_str() }, f) {
            ("none", _) => {}
            (_, 3) => g.pointer(100.0),
            (_, 10) => g.button(true),
            (_, 12) => g.button(false),
            (_, 60) => g.pointer(150.0),
            (_, 120) => g.pointer(70.0),
            (_, 200) => g.pointer(110.0),
            (_, 400) => g.pointer(60.0),
            (_, 600) => g.pointer(130.0),
            _ => {}
        }
        if f == next {
            g.key(crack_core::Key::Cheat);
            g.key(crack_core::Key::NextLevel);
        }
        if frames.contains(&f) {
            g.render(&mut fb);
            write_png(&format!("{out}_{f}.png"), &fb);
            println!("frame {f}: {}", g.info);
        }
        g.step();
    }
}

/// Intro run: frame f = state after f steps (like the HTML loop: steps, then render).
fn intro(screen: &str, frames: &[u64], out: &str, click: u64) {
    let last = *frames.iter().max().unwrap();
    match screen {
        "intro1" => {
            let mut s = intro1::Intro1::new(Arc::new(Intro1Assets::load()));
            let mut fb = vec![0u32; intro1::FB_W * intro1::H];
            for f in 0..=last {
                if f == click {
                    s.button(true);
                }
                if f == click + 2 {
                    s.button(false);
                }
                if frames.contains(&f) {
                    s.render(&mut fb);
                    write_png_sized(&format!("{out}_{f}.png"), &fb, intro1::FB_W, intro1::H);
                    println!("frame {f}: {:?}", s.phase());
                }
                if !s.done() {
                    s.step();
                }
            }
        }
        "intro2" => {
            let mut s = intro2::Intro2::new(Arc::new(Intro2Assets::load()));
            let mut fb = vec![0u32; intro2::FB_W * intro2::H];
            for f in 0..=last {
                if f == click {
                    s.click();
                }
                if frames.contains(&f) {
                    s.render(&mut fb);
                    write_png_sized(&format!("{out}_{f}.png"), &fb, intro2::FB_W, intro2::H);
                    println!("frame {f}: {:?} counter {}", s.phase(), s.counter());
                }
                s.step();
                s.take_music();
            }
        }
        _ => panic!("--screen game|intro1|intro2"),
    }
}

/// Scripted events, comma separated `frame:action:args`: `move:x:y`, `down:L|M|R:x:y`, `up:L|M|R`, `key:NAME` (browser
/// `KeyboardEvent.key`), `wheel:dy`. Order per frame like the HTML loop: render, events, step.
fn screen(name: &str, frames: &[u64], out: &str, events: &str, score: i64) {
    let ev: Vec<Vec<String>> = events.split(',').filter(|e| !e.is_empty()).map(|e| e.split(':').map(String::from).collect()).collect();
    let last = *frames.iter().max().unwrap();
    let btn = |s: &str| match s {
        "L" => Button::Left,
        "R" => Button::Right,
        _ => Button::Middle,
    };
    let f64a = |v: &Vec<String>, i: usize| v[i].parse::<f64>().unwrap();
    if name == "menu" {
        let mut m = Menu::new(Arc::new(MenuAssets::load()), Default::default());
        let mut fb = vec![0u32; menu::W * menu::H];
        for f in 0..=last {
            if frames.contains(&f) {
                m.render(&mut fb);
                write_png_sized(&format!("{out}_{f}.png"), &fb, menu::W, menu::H);
                println!("frame {f}: selected {} result {:?}", m.selected(), m.result());
            }
            for e in ev.iter().filter(|e| e[0].parse::<u64>().unwrap() == f) {
                match e[1].as_str() {
                    "move" => m.pointer(f64a(e, 2), f64a(e, 3)),
                    "down" => m.mouse_down(btn(&e[2]), f64a(e, 3), f64a(e, 4)),
                    "up" => m.mouse_up(btn(&e[2])),
                    "key" => match e[2].as_str() {
                        "ArrowDown" => m.key(MenuKey::Down),
                        "ArrowUp" => m.key(MenuKey::Up),
                        "Space" | "h" | "H" => m.key(MenuKey::Hisc),
                        "c" | "C" => m.key(MenuKey::Coconut),
                        "Enter" => m.key(MenuKey::Enter),
                        _ => {}
                    },
                    _ => {}
                }
            }
            m.step();
        }
    } else {
        let mode = if score >= 0 { hiscore::Mode::NewScore(score) } else { hiscore::Mode::Browse };
        let mut h = Hiscore::new(Arc::new(HiscoreAssets::load()), None, mode, 1);
        h.blink = false;
        let mut fb = vec![0u32; hiscore::W * hiscore::H];
        for f in 0..=last {
            if frames.contains(&f) {
                h.render(&mut fb);
                write_png_sized(&format!("{out}_{f}.png"), &fb, hiscore::W, hiscore::H);
                println!("frame {f}: result {:?}", h.result());
            }
            for e in ev.iter().filter(|e| e[0].parse::<u64>().unwrap() == f) {
                match e[1].as_str() {
                    "key" => h.key(match e[2].as_str() {
                        "Enter" => HiKey::Enter,
                        "Backspace" => HiKey::Backspace,
                        "Escape" => HiKey::Esc,
                        "ArrowDown" => HiKey::Down,
                        "ArrowUp" => HiKey::Up,
                        "PageDown" => HiKey::PageDown,
                        "PageUp" => HiKey::PageUp,
                        "Home" => HiKey::Home,
                        "End" => HiKey::End,
                        "Space" => HiKey::Char(' '),
                        k if k.chars().count() == 1 => HiKey::Char(k.chars().next().unwrap()),
                        _ => HiKey::Other,
                    }),
                    "wheel" => h.wheel(f64a(e, 2)),
                    "down" => h.mouse_down(),
                    _ => {}
                }
            }
            h.step();
        }
    }
}
