//! State trace of the game screen for the comparison with the C core (port/core/test/trace.c, same scripts):
//! cargo run -p crack-core --release --example trace -- --seed 7 --frames 3000 --script follow
//! Scripts: `wave` (pointer moves back and forth, independent of the game) and `follow` (pointer under the ball);
//! both press the button at frame 10 and every 300 frames. `--demo` = demo mode (no input).
//! `--keys 500:c,900:x,...` = game keys at frames (c cheat, x/y next/previous level, d lose life, e/n size, 0-5,
//! l door, k enemy, p pause, r restart, q quit, s sound). `--coconut` = coconut game on (LGameCnt 2), it ends with 3 nuts.
use crack_core::assets::Assets;
use crack_core::{Game, Key, Options, Phase};
use std::sync::Arc;

fn main() {
    let mut opt = Options::default();
    let (mut frames, mut script) = (3000u64, String::from("follow"));
    let mut keys: Vec<(u64, char)> = Vec::new();
    let args: Vec<String> = std::env::args().collect();
    let mut i = 1;
    while i < args.len() {
        let v = args.get(i + 1).cloned().unwrap_or_default();
        match args[i].as_str() {
            "--seed" => opt.seed = v.parse().unwrap(),
            "--frames" => frames = v.parse().unwrap(),
            "--script" => script = v,
            "--stage" => opt.stage = v.chars().next().unwrap(),
            "--level" => opt.level = v.parse().unwrap(),
            "--keys" => keys = v.split(',').map(|k| (k[..k.len() - 2].parse().unwrap(), k.chars().last().unwrap())).collect(),
            "--coconut" => {
                opt.coconut = true;
                opt.lgame = 2;
                i -= 1;
            }
            "--demo" => {
                opt.demo = true;
                i -= 1;
            }
            a => panic!("unknown argument {a}"),
        }
        i += 2;
    }
    let mut g = Game::new(Arc::new(Assets::load()), opt.clone());
    for f in 0..frames {
        if !opt.demo {
            let gx = if script == "wave" {
                let t = (f * 2) % 360;
                let tri = if t < 180 { t } else { 360 - t };
                40 + tri as i64
            } else if script.starts_with("catch") {
                // compare_game.py CATCH: under the falling bonus while the ball is high, else under the ball
                let p = g.probe();
                let off = [0, 4, -4, 8, -8][((f / 250) % 5) as usize];
                let t2 = [19, 18, 17, 16, 15, 15][p.size] as i64;
                let bonus = p.fall && p.fh > 0 && (p.by < 150 || (p.fv > 190 && p.by < 195));
                let mut t = if bonus { 2 * (p.fh as i64 - 74) - t2 } else { 2 * p.bx as i64 - 162 + off };
                if script == "catch-even" && bonus {
                    t &= !1;
                }
                (if p.revers { 148 - t } else { t }) + 46
            } else {
                let off = [0, 4, -4, 8, -8][((f / 250) % 5) as usize];
                2 * g.probe().bx as i64 - 162 + 46 + off
            };
            g.pointer(gx as f64);
            if f == 10 || (f >= 300 && f % 300 == 0) {
                g.button(true);
            }
            if f == 12 || (f >= 300 && f % 300 == 2) {
                g.button(false);
            }
        }
        for &(kf, kc) in &keys {
            if kf == f {
                g.key(match kc {
                    'c' => Key::Cheat,
                    'x' => Key::NextLevel,
                    'y' => Key::PrevLevel,
                    'd' => Key::LoseLife,
                    'e' => Key::Enlarge,
                    'n' => Key::Normal,
                    'l' => Key::Door,
                    'k' => Key::Enemy,
                    'p' => Key::Pause,
                    'r' => Key::Restart,
                    'q' => Key::Quit,
                    's' => Key::Sound,
                    d @ '0'..='5' => Key::Size(d as u8 - b'0'),
                    k => panic!("unknown key {k}"),
                });
            }
        }
        if g.phase() == Phase::Coconut {
            g.coconut_done(3);
        }
        g.step();
        let mut line = g.trace();
        for s in g.take_sounds() {
            line += &format!(" s{},{},{},{},{},{},{}", s.snd as i32, s.chan, s.frames, s.offset, (s.gain * 256.0) as i32, s.period, s.looped.map_or(-1, |p| p as i32));
        }
        println!("{line}");
    }
}
