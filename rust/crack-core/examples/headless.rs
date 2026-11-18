//! Headless run for tests: scripted input, PNG dumps of chosen frames.
//! cargo run -p crack-core --release --example headless -- --seed 7 --frames 100,300 --out /tmp/rust
//! Intros: `--screen intro1|intro2 [--click F]` (hires PNGs: 712x284 / 640x230; click = mouse button at frame F).
use crack_core::assets::{Assets, Intro1Assets, Intro2Assets};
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
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        match a.as_str() {
            "--seed" => opt.seed = args.next().unwrap().parse().unwrap(),
            "--stage" => opt.stage = args.next().unwrap().chars().next().unwrap(),
            "--level" => opt.level = args.next().unwrap().parse().unwrap(),
            "--frames" => frames = args.next().unwrap().split(',').map(|s| s.parse().unwrap()).collect(),
            "--out" => out = args.next().unwrap(),
            "--script" => script = args.next().unwrap(),
            "--screen" => screen = args.next().unwrap(),
            "--click" => click = args.next().unwrap().parse().unwrap(),
            _ => {}
        }
    }
    if screen != "game" {
        return intro(&screen, &frames, &out, click);
    }
    let mut g = Game::new(Arc::new(Assets::load()), opt);
    let mut fb = vec![0u32; W * H];
    let last = *frames.iter().max().unwrap();
    for f in 0..=last {
        // scripted input (identical to tools/headless_compare.py)
        match (script.as_str(), f) {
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
