//! Intro 2 (Herby Stone carves the logo, `intro2.S`): port of `port/templates/intro2_template.html`, function by function.
//! Screen: 320x230 (208 lores rows + a hires copyright line below); `render` writes 640x230 (each lores pixel twice).
//! The music (two MP3s) is played by the front end: `take_music()` returns the requests.
use crate::assets::Intro2Assets;
use crate::topaz;
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 230;
pub const FB_W: usize = 2 * W; // render buffer is hires
const VR: usize = 208; // lores rows visible (display window 56..264), hires text below
const SW: usize = 64 * 25; // bob sheet width
const S_ORDER: [usize; 36] = [1, 34, 2, 33, 4, 31, 6, 29, 8, 27, 10, 25, 12, 23, 14, 21, 16, 19, 18, 17, 20, 15, 22, 13, 24, 11, 26, 9, 28, 7, 30, 5, 32, 3, 34, 1];
const GRAD: [u32; 9] = [0xeeeeee, 0xddddee, 0xccccee, 0xbbbbee, 0xaaaaee, 0x9999ee, 0x7777ee, 0x5555ee, 0x3333ee];
const TEXT: &str = "   © 1988-95 by René Straub";

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Phase {
    Boot,
    Reveal,
    Main,
    Fade,
    Done,
}

/// Music request for the front end (HTML: two `<audio>` elements).
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Music {
    /// Start song 0 (A) or 1 (B) at `at` seconds; the other song stops.
    Play { song: usize, at: f64 },
    /// Volume 0..1 of the playing song.
    Volume(f32),
    Stop,
}

#[derive(Clone)]
struct Bob {
    x: i32,
    y: i32,
    img: i32,
    speed: i32,
    sc: i32,
    ao: usize,
    seq: Option<Vec<i32>>,
    mv: Vec<i32>,
    pi: usize,
    pause: i32,
    mc: i32,
}

#[derive(Clone, Copy)]
struct Snap {
    x: i32,
    y: i32,
    img: i32,
}

#[derive(Clone, Copy)]
struct Vine {
    col: i32,
    vstop: i32,
}

pub struct Intro2 {
    a: Arc<Intro2Assets>,
    base_pal: [u32; 32],
    row_pal: Vec<[u32; 32]>,
    phase: Phase,
    pf: usize,
    counter: i32,
    base: Vec<u8>,
    list: Vec<Bob>, // bobs 1..3, after counter 800 only bob 4
    bob4: Bob,      // bob 4 lives here while it is not in the list
    bob4_in_list: bool,
    stone_k: usize,
    sbuf: Vec<u8>,
    timer: i32,
    tcnt: i32,
    tp: usize,
    vine: Option<Vine>,
    snap: Option<Vec<Snap>>,
    frozen: Option<Vec<u8>>,
    music: Vec<Music>,
}

fn c12(r: u32, g: u32, b: u32) -> u32 {
    (r * 17) << 16 | (g * 17) << 8 | b * 17
}

fn mk_bob(a: &Intro2Assets, n: usize, x: i32, y: i32, img: i32) -> Bob {
    let k = n.to_string();
    Bob {
        x,
        y,
        img,
        speed: if n == 4 { 0 } else { 4 },
        sc: 0,
        ao: 0,
        seq: a.tables.seq.get(&k).cloned(),
        mv: a.tables.mov.get(&k).cloned().unwrap_or_default(),
        pi: 0,
        pause: 0,
        mc: 0,
    }
}

fn move_bob(b: &mut Bob) {
    b.mc += 1;
    if b.mc != 1 {
        return;
    }
    b.mc = 0; // MoveSpeed 1
    let m = &b.mv;
    if m.is_empty() {
        return;
    }
    let (Some(&w0), Some(&w1)) = (m.get(b.pi), m.get(b.pi + 1)) else { return };
    if w0 == 0 && w1 == 0 {
        return;
    }
    if w0 == -2 {
        b.x = w1;
        b.y = m[b.pi + 2];
        b.pi += 3;
        return;
    }
    if w0 == -1 {
        b.pi += 2;
        b.pause = w1;
    }
    if b.pause != 0 {
        b.pause -= 1;
        return;
    }
    if w0 == b.x && w1 == b.y {
        b.pi += 2;
    }
    if w0 != b.x {
        b.x += if w0 > b.x { 1 } else { -1 };
    }
    if w1 != b.y {
        b.y += if w1 > b.y { 1 } else { -1 };
    }
}

fn anim_bob(b: &mut Bob) {
    b.sc += 1;
    if b.sc != b.speed {
        return;
    }
    b.sc = 0;
    let Some(seq) = &b.seq else { return };
    loop {
        match seq.get(b.ao / 2) {
            Some(&-3) => return,
            Some(&-1) | None => {
                b.ao = 0;
                continue;
            }
            Some(&d) => {
                b.img = d;
                b.ao += 2;
                return;
            }
        }
    }
}

impl Intro2 {
    pub fn new(a: Arc<Intro2Assets>) -> Intro2 {
        let mut base_pal = [0u32; 32];
        for (i, p) in a.tables.pal.iter().take(32).enumerate() {
            base_pal[i] = (p[0] as u32) << 16 | (p[1] as u32) << 8 | p[2] as u32;
        }
        let mut row_pal = Vec::with_capacity(VR);
        const T: [(i32, u32); 11] = [(0xe0, 3), (0xd0, 5), (0xc0, 6), (0xb0, 7), (0xa0, 8), (0x90, 9), (0x80, 10), (0x70, 11), (0x60, 12), (0x58, 13), (0x40, 14)];
        for r in 0..VR {
            let line = 56 + r as i32;
            let mut p = base_pal;
            p[0] = c12(2, 2, 2); // copper $3821: COLOR00=$222 from the top of the window
            let v = T.iter().find(|(l, _)| line >= *l).map(|t| t.1).unwrap_or(15);
            p[29] = c12(0, 0, v); // sky gradient: COLOR29 changes every few lines
            if line >= 0x76 {
                p[31] = c12(9, 5, 0); // $7621: COLOR31=$950 (scroller letters)
            }
            row_pal.push(p);
        }
        let bob4 = mk_bob(&a, 4, 720, 0, 23);
        let mut s = Intro2 {
            a,
            base_pal,
            row_pal,
            phase: Phase::Boot,
            pf: 0,
            counter: 0,
            base: vec![0; W * H],
            list: Vec::new(),
            bob4,
            bob4_in_list: false,
            stone_k: 0,
            sbuf: vec![1; 160 * 20],
            timer: 0,
            tcnt: 0,
            tp: 0,
            vine: None,
            snap: None,
            frozen: None,
            music: Vec::new(),
        };
        s.reset();
        s
    }

    pub fn reset(&mut self) {
        self.base = vec![0; W * H];
        self.phase = Phase::Boot;
        self.pf = 0;
        self.counter = 0;
        self.stone_k = 0;
        self.timer = 0;
        self.tcnt = 0;
        self.tp = 0;
        self.frozen = None;
        self.snap = None;
        self.vine = None;
        self.sbuf = vec![1; 160 * 20]; // plane 0 all ones (InitSource)
        let mut l = Vec::new();
        for n in 1..=3 {
            let mut b = mk_bob(&self.a, n, 0, 0, 0);
            b.x = b.mv[0];
            b.y = b.mv[1];
            b.pi = 2;
            l.push(b);
        }
        self.list = l;
        self.bob4 = mk_bob(&self.a, 4, 720, 0, 23);
        self.bob4_in_list = false;
        self.music.push(Music::Stop);
    }

    pub fn phase(&self) -> Phase {
        self.phase
    }
    pub fn counter(&self) -> i32 {
        self.counter
    }
    pub fn done(&self) -> bool {
        self.phase == Phase::Done
    }
    pub fn take_music(&mut self) -> Vec<Music> {
        std::mem::take(&mut self.music)
    }

    /// Left mouse button: quits the intro (main loop: btst #6,$bfe001 -> Break -> DelScr fade-out).
    pub fn click(&mut self) {
        if self.phase == Phase::Main {
            self.start_fade();
        }
    }

    fn bg_row(&self, r: usize) -> &[u8] {
        &self.a.bg.idx[r * W..r * W + W]
    }

    fn reveal_rows(&mut self, k: usize) {
        // CopyToScr: two interlaced rows per iteration, two iterations per frame
        for i in 2 * k..=2 * k + 1 {
            if i >= 104 {
                break;
            }
            for r in [1 + 2 * i, 206 - 2 * i] {
                let row = self.bg_row(r).to_vec();
                self.base[r * W..r * W + W].copy_from_slice(&row);
            }
        }
    }

    fn clear_rows(&mut self, k: usize) {
        for i in 2 * k..=2 * k + 1 {
            if i >= 104 {
                break;
            }
            for r in [1 + 2 * i, 206 - 2 * i] {
                self.base[r * W..r * W + W].fill(0);
                if let Some(f) = &mut self.frozen {
                    f[r * W..r * W + W].fill(0);
                }
            }
        }
    }

    fn full_bg(&mut self) {
        let n = W * H;
        self.base.copy_from_slice(&self.a.bg.idx[..n]);
    }

    fn print_tick(&mut self) {
        // Print / scroll / WriteLetter
        if self.timer > 0 {
            self.timer -= 1;
            return;
        }
        let mut nb = vec![0u8; 160 * 20];
        for r in 0..20 {
            for x in 0..144 {
                nb[r * 160 + x] = self.sbuf[r * 160 + x + 3];
            }
            for x in 0..13 {
                nb[r * 160 + x] = 1;
            }
            for x in 144..160 {
                nb[r * 160 + x] = self.sbuf[r * 160 + x];
            }
        }
        self.sbuf = nb;
        self.tcnt += 1;
        if self.tcnt <= 1 {
            return;
        }
        self.tcnt = 0;
        let t = &self.a.tables.text;
        if t[self.tp] == 0 {
            self.tp = 0;
        }
        if t[self.tp] == -1 {
            self.timer = t[self.tp + 1];
            self.tp += 2;
            return;
        }
        let g = ((t[self.tp] - 32) * 10) as usize;
        self.tp += 1;
        for r in 0..10 {
            let by = self.a.tables.font[g + r];
            for b in 0..8 {
                if (by >> (7 - b)) & 1 != 0 {
                    self.sbuf[(5 + r) * 160 + 128 + b] = 31;
                }
            }
        }
    }

    fn step_main(&mut self) {
        let c = self.counter;
        if c > 10420 {
            self.start_fade();
            return;
        }
        // Liane (vine sprite) uses bob4's position before it moves
        let b4 = if self.bob4_in_list { &self.list[0] } else { &self.bob4 };
        let mut d0 = b4.x + 4;
        if d0 == 378 {
            d0 -= 20;
        }
        d0 -= 246;
        self.vine = Some(Vine { col: d0 - 129, vstop: (b4.y + 59).min(160) });
        let b4x = b4.x;
        if b4x == 378 {
            if self.bob4_in_list {
                self.list[0].img = 24;
            } else {
                self.bob4.img = 24;
            }
        }
        // DrawBobs: stone reveal, snapshot (image as drawn), animation step
        if (365..=436).contains(&c) {
            let a = S_ORDER[self.stone_k.min(35)];
            for x in 0..144 {
                self.base[(123 + a) * W + 80 + x] = self.a.stone.idx[a * 144 + x];
            }
            if c & 1 == 0 {
                self.stone_k += 1;
            }
        }
        self.snap = Some(self.list.iter().map(|b| Snap { x: b.x, y: b.y, img: b.img }).collect());
        for b in self.list.iter_mut() {
            anim_bob(b);
        }
        for b in self.list.iter_mut() {
            move_bob(b);
        }
        if c >= 900 {
            self.print_tick();
        }
        self.counter += 1;
        if self.counter == 800 {
            self.list = vec![self.bob4.clone()];
            self.bob4_in_list = true;
        }
        self.audio_events();
    }

    fn audio_events(&mut self) {
        if self.counter == 466 {
            self.music.push(Music::Play { song: 0, at: 0.0 });
        }
        if self.counter == 1051 {
            self.music.push(Music::Play { song: 1, at: 0.0 });
        }
    }

    fn start_fade(&mut self) {
        // as in the HTML port: the phase is switched before the snapshot, so the frozen picture has no bobs/scroller
        self.phase = Phase::Fade;
        self.pf = 0;
        self.frozen = Some(self.compose_idx());
    }

    /// One 50 Hz frame.
    pub fn step(&mut self) {
        match self.phase {
            Phase::Boot => {
                self.pf += 1;
                if self.pf >= 40 {
                    self.phase = Phase::Reveal;
                    self.pf = 0;
                }
            }
            Phase::Reveal => {
                self.reveal_rows(self.pf);
                self.pf += 1;
                if self.pf >= 52 {
                    self.phase = Phase::Main;
                    self.pf = 0;
                    self.full_bg();
                }
            }
            Phase::Main => self.step_main(),
            Phase::Fade => {
                self.clear_rows(self.pf);
                let v = ((128.0 - 2.0 * self.pf as f32) / 128.0).max(0.0);
                self.music.push(Music::Volume(v * v));
                self.pf += 1;
                if self.pf >= 52 {
                    self.phase = Phase::Done;
                    self.music.push(Music::Stop);
                }
            }
            Phase::Done => {}
        }
    }

    fn draw_bob_idx(&self, out: &mut [u8], b: &Snap) {
        if b.img < 0 {
            return;
        }
        let s = (b.x & 15) as usize;
        let b0 = b.y * 48 + ((b.x >> 3) & !1);
        let ox = b.img as usize * 64;
        let bd = &self.a.bobs;
        for r in 0..72 {
            for p in 0..64 - s {
                let o = r * SW + ox + p;
                if !bd.mask[o] {
                    continue;
                }
                let abs = (b0 + r as i32 * 48) * 8 + (p + s) as i32;
                if abs < 0 {
                    continue;
                }
                let (row, col) = (abs as usize / 384, abs as usize % 384);
                if col < W && row < VR {
                    out[row * W + col] = bd.idx[o];
                }
            }
        }
    }

    fn compose_idx(&self) -> Vec<u8> {
        let mut out = self.base[..W * VR].to_vec();
        if self.phase == Phase::Main || self.frozen.is_some() {
            if let Some(snap) = &self.snap {
                for b in snap {
                    self.draw_bob_idx(&mut out, b);
                }
            }
            if self.counter >= 900 {
                // CopyScroll: mask (BltCon0 ASH=15) and text (BSH=15) are both shifted right by 15 px
                let mk = &self.a.tables.mask;
                for r in 0..20 {
                    for m in 0..129 {
                        if (mk[r * 18 + (m >> 3)] >> (7 - (m & 7))) & 1 != 0 {
                            out[(62 + r) * W + 95 + m] = self.sbuf[r * 160 + m];
                        }
                    }
                }
            }
        }
        out
    }

    /// Render into `out` (640x230, 0x00RRGGBB).
    pub fn render(&self, out: &mut [u32]) {
        let show_black = matches!(self.phase, Phase::Boot | Phase::Done);
        let composed;
        let idx: &[u8] = match &self.frozen {
            Some(f) => f,
            None => {
                composed = self.compose_idx();
                &composed
            }
        };
        let put = |out: &mut [u32], r: usize, x: usize, c: u32| {
            out[r * FB_W + 2 * x] = c;
            out[r * FB_W + 2 * x + 1] = c;
        };
        for r in 0..VR {
            let p = &self.row_pal[r];
            for x in 0..W {
                put(out, r, x, if show_black { 0 } else { p[idx[r * W + x] as usize & 31] });
            }
        }
        out[VR * FB_W..H * FB_W].fill(0);
        if !show_black && matches!(self.phase, Phase::Main | Phase::Fade) {
            if let Some(v) = self.vine {
                let last = (v.vstop - 57).min(VR as i32 - 1);
                let cols = [self.base_pal[27], self.base_pal[26], self.base_pal[25]];
                for r in 0..=last.max(-1) {
                    for (k, &c) in cols.iter().enumerate() {
                        let x = v.col + 2 + k as i32;
                        if (0..W as i32).contains(&x) {
                            put(out, r as usize, x as usize, c);
                        }
                    }
                }
            }
        }
        if self.phase != Phase::Boot {
            // Move(420,10): glyph rows 3..10 of the 12 hires lines
            topaz::draw(out, FB_W, 420, VR + 3, TEXT, &GRAD);
        }
    }
}
