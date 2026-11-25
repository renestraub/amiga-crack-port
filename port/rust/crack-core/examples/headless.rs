//! Headless run for tests: scripted input, PNG dumps of chosen frames.
//! cargo run -p crack-core --release --example headless -- --seed 7 --frames 100,300 --out /tmp/rust
//! Demo mode: `--demo` (no scripted input).
//! Intros: `--screen intro1|intro2 [--click F]` (hires PNGs: 712x284 / 640x230; click = mouse button at frame F).
//! Coconut game: `--screen coconut` (scripted input, see `coconut()`). In the game: `--lgame N --nuts N` (with `--next F`): the
//! level change plays the coconut game, which ends at once with N coconuts.
//! Menu / hall of fame: `--screen menu|hiscore [--score N] [--events "f:action:args,..."]` (see `screen()` below;
//! the same event strings drive the HTML page in `rust/tools/compare_screen.py`).
use crack_core::assets::{Assets, CoconutAssets, HiscoreAssets, Intro1Assets, Intro2Assets, MenuAssets};
use crack_core::coconut::{self, Coconut};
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
    let mut nuts = 0;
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
            "--lgame" => {
                opt.coconut = true;
                opt.lgame = args.next().unwrap().parse().unwrap();
            }
            "--nuts" => nuts = args.next().unwrap().parse().unwrap(),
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
    if screen == "coconut" {
        return coconut(&frames, &out, opt.seed);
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
        if (script == "catch" || script == "catch-even") && !opt_demo {
            // bonus test (same formulas as rust/tools/compare_game.py --script catch): launch at 10, a click every 300 frames
            // (laser shot, hold release, ends Auto); the paddle follows the ball with a changing offset, or moves under a
            // visible falling bonus while the ball is high (y < 150) or the bonus is about to be caught; pointer x = paddle position (MousX) + 46, mirrored while the mouse is reversed (bonus 17)
            if f == 10 || (f >= 300 && f % 300 == 0) {
                g.button(true);
            }
            if f == 12 || (f >= 302 && f % 300 == 2) {
                g.button(false);
            }
            if f >= 3 {
                const TAB2: [i32; 6] = [19, 18, 17, 16, 15, 15];
                let p = g.probe();
                let off = [0, 4, -4, 8, -8][(f / 250 % 5) as usize];
                // chase a visible falling bonus only while the ball is high up
                // catch-even: an even MousX at the catch (bonus 17: second paddle instead of the reversed mouse)
                let even = if script == "catch-even" { !1 } else { !0 };
                let t = if p.fall && p.fh > 0 && (p.by < 150 || (p.fv > 190 && p.by < 195)) { (2 * (p.fh - 74) - TAB2[p.size]) & even } else { 2 * p.bx - 162 + off };
                g.pointer((if p.revers { 148 - t } else { t } + 46) as f64);
            }
        }
        match (if opt_demo || script.starts_with("catch") { "none" } else { script.as_str() }, f) {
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
            let p = g.probe();
            println!(
                "frame {f}: {}  catches {:?}  [laser {} hold {} auto {} door {} twoball {} twoschl {} revers {}]",
                g.info, p.catches, p.laser as u8, p.hold as u8, p.auto as u8, p.door as u8, p.twoball as u8, p.twoschl as u8, p.revers as u8
            );
        }
        g.step();
        g.coconut_done(nuts); // only acts while the game waits for the coconut game
    }
}

/// Coconut game, scripted input (same formulas as rust/tools/compare_coconut.py): chase the coconut, every 5th stretch
/// walk right / left blindly, a jump now and then, every third stretch uses the mouse direction instead of the keys.
fn coconut(frames: &[u64], out: &str, seed: u32) {
    let a = Arc::new(Assets::load());
    let mut c = Coconut::new(Arc::new(CoconutAssets::load()), &a.font, seed);
    let mut fb = vec![0u32; coconut::W * coconut::H];
    for f in 0..=*frames.iter().max().unwrap() {
        if frames.contains(&f) {
            c.render(&mut fb);
            write_png_sized(&format!("{out}_{f}.png"), &fb, coconut::W, coconut::H);
            println!("frame {f}: nuts {} result {:?}", c.nuts(), c.result());
        }
        let k = f / 70;
        let (dir, mouse) = ((k * 7 + k * k) % 5, k % 3 == 2); // 0,3 right  1,4 left  2 stand
        let (hx, himg, nx, nimg) = c.probe();
        let d = nx - (hx + 21 + if himg >= 10 { 50 } else { 0 });
        let (r, l) = if k % 5 == 4 { (dir == 0 || dir == 3, dir == 1 || dir == 4) } else { (nimg == 33 && d > 8, nimg == 33 && d < -8) };
        c.key(coconut::Key::Right, r && !mouse);
        c.key(coconut::Key::Left, l && !mouse);
        c.key(coconut::Key::Jump, f % 390 == 320);
        if mouse {
            c.mouse_motion(if r { 3.0 } else if l { -3.0 } else { 0.0 });
        }
        c.step();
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
