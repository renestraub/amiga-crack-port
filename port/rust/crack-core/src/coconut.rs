//! Coconut game (CCNut / CCNInt of game.s, 1987 Christian Haller, graphics Orlando): Herby Stone catches falling
//! coconuts in his bowl for 1583 frames. Port of `port/templates/coconut_template.html`, function by function; 320x256.
//! Additions (not in the HTML page): visible pause text, a click ends the pause, clicks between two frames count.
use crate::assets::CoconutAssets;
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 256;
const TIMEOUT: i32 = 1583; // Timer: StopCnt after 1583 frames (31.7 s)
const END_WAIT: i32 = 40; // the last picture stays

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Key {
    Left,
    Right,
    Jump,
}

struct Pos {
    x: i32,
    y: i32,
    img: i32,
}

struct Worm {
    p: Pos,
    ac: i32,
    ai: usize,
    mi: usize,
    rem: i32,
    bits: i32,
}

pub struct Coconut {
    a: Arc<CoconutAssets>,
    font: Vec<u8>, // game font, for the pause text
    seed: u32,
    h: Pos,
    w: Worm,
    n: Pos,
    anim_counter: i32,
    wait_counter: i32,
    wait_lock: i32,
    jump_lock: bool,
    hupf_off: usize,
    x_off: i32,
    nut_counter: i32,
    timer: i32,
    stop_cnt: bool,
    end_wait: i32,
    done: bool,
    quit: bool,
    nut22: i32,
    y1: i32,
    y2: i32,
    flag1: i32,
    spr2: [u16; 16],
    spr3: [u16; 16],
    cnt1: [u16; 16],
    cnt2: [u16; 16],
    colbuf: Vec<i32>,
    cyc_cnt: i32,
    // input
    dx_acc: f64,
    btn: bool,
    clicked: bool, // pressed since the last frame (a tap can be down + up between two frames)
    key_l: bool,
    key_r: bool,
    key_j: bool,
    paused: bool,
    // picture of the last step (drawn before the snake and the colours move on, like the HTML page)
    scr: Vec<u8>,
    pal: Vec<u32>,
}

/// DrawBobs2 (blitter cookie-cut at word aligned x, shift x&15): the last (x&15) columns of a row are cut off, x beyond
/// the line wraps into the next line. 255 = transparent.
fn bob(dst: &mut [u8], src: &[u8], (w, h): (i32, i32), fr: i32, x: i32, y: i32) {
    let s = x & 15;
    let base = fr * w * h;
    for r in 0..h {
        let yy = y + r;
        if !(0..H as i32).contains(&yy) {
            continue;
        }
        for c in 0..w - s {
            let v = src[(base + r * w + c) as usize];
            let o = yy * W as i32 + x + c;
            if v != 255 && (0..(W * H) as i32).contains(&o) {
                dst[o as usize] = v;
            }
        }
    }
}

/// Sprite lines at y = 8.
fn spr(dst: &mut [u8], arr: &[u16; 16], x: usize, col: u8) {
    for (r, line) in arr.iter().enumerate() {
        for b in 0..16 {
            if (line >> (15 - b)) & 1 != 0 && x + b < W {
                dst[(8 + r) * W + x + b] = col;
            }
        }
    }
}

impl Coconut {
    pub fn new(a: Arc<CoconutAssets>, font: &[u8], seed: u32) -> Coconut {
        let mut c = Coconut {
            h: Pos { x: 0, y: 123, img: 0 },                                                       // Bob12 Herby
            w: Worm { p: Pos { x: 0, y: 150, img: 29 }, ac: 0, ai: 0, mi: 0, rem: 0, bits: 0 }, // Bob22 snake (MovePrg22, AnimSeq22)
            n: Pos { x: 0, y: 0, img: 33 },                                                        // Bob32 coconut
            anim_counter: 0,
            wait_counter: 0,
            wait_lock: 0,
            jump_lock: false,
            hupf_off: 0,
            x_off: 0,
            nut_counter: 0,
            timer: 0,
            stop_cnt: false,
            end_wait: 0,
            done: false,
            quit: false,
            nut22: 23,
            y1: 160,
            y2: 160,
            flag1: 0,
            spr2: [0; 16],
            spr3: [0; 16],
            cnt1: [0; 16],
            cnt2: [0; 16],
            colbuf: a.tables.palette.clone(),
            cyc_cnt: 0,
            dx_acc: 0.0,
            btn: false,
            clicked: false,
            key_l: false,
            key_r: false,
            key_j: false,
            paused: false,
            scr: vec![0; W * H],
            pal: Vec::new(),
            font: font.to_vec(),
            seed,
            a,
        };
        for i in 0..16 {
            c.spr2[i] = c.dw(c.y2 + i as i32); // WSpr: first 16 lines of the strip at y=160 (digit 9)
            c.spr3[i] = c.dw(c.y1 + i as i32);
        }
        c.draw();
        c
    }

    // ---------------------------------------------------------------- public interface
    /// Set when the game is over (NutCounter) or was left with Esc (0 coconuts count).
    pub fn result(&self) -> Option<i32> {
        if self.quit {
            Some(0)
        } else if self.done {
            Some(self.nut_counter)
        } else {
            None
        }
    }
    pub fn nuts(&self) -> i32 {
        self.nut_counter
    }
    /// Esc: leave the game.
    pub fn quit(&mut self) {
        self.quit = true;
    }
    pub fn is_paused(&self) -> bool {
        self.paused
    }
    pub fn toggle_pause(&mut self) {
        self.paused = !self.paused;
        self.dx_acc = 0.0;
        self.clicked = false;
    }
    /// Raw horizontal mouse movement: only its direction per frame counts (AskMouse).
    pub fn mouse_motion(&mut self, dx: f64) {
        self.dx_acc += dx;
    }
    /// Mouse button / tap: jump (ends a pause).
    pub fn button(&mut self, down: bool) {
        if down && self.paused {
            self.toggle_pause();
            return;
        }
        self.btn = down;
        self.clicked |= down;
    }
    pub fn key(&mut self, k: Key, down: bool) {
        match k {
            Key::Left => self.key_l = down,
            Key::Right => self.key_r = down,
            Key::Jump => self.key_j = down,
        }
    }
    /// For test scripts: (Herby x, image, coconut x, image).
    #[doc(hidden)]
    pub fn probe(&self) -> (i32, i32, i32, i32) {
        (self.h.x, self.h.img, self.n.x, self.n.img)
    }

    // ---------------------------------------------------------------- helpers
    fn rnd(&mut self) -> i32 {
        self.seed = self.seed.wrapping_mul(1664525).wrapping_add(1013904223);
        (self.seed >> 24) as i32
    }
    /// CCNDigits: 256 lines x 1 word.
    fn dw(&self, i: i32) -> u16 {
        let i = i as usize * 2;
        u16::from_be_bytes([self.a.digits[i], self.a.digits[i + 1]])
    }

    // ---------------------------------------------------------------- DoTheSprite
    /// BLS: digit d = strip block d+1.
    fn bls(&self, d: i32) -> [u16; 16] {
        std::array::from_fn(|i| self.dw(16 + 16 * d + i as i32))
    }
    /// Scroll down one line, new line from the strip, line 14 cleared.
    fn dospr(arr: &mut [u16; 16], line: u16) {
        arr.copy_within(0..15, 1);
        arr[0] = line;
        arr[14] = 0;
    }
    fn do_the_sprite(&mut self) {
        if self.nut_counter != self.nut22 {
            self.nut22 = self.nut_counter;
            self.cnt1 = self.bls(self.nut_counter % 10);
            self.cnt2 = self.bls(self.nut_counter / 10 % 10);
        }
        self.y1 -= 1;
        if self.y1 == 16 {
            self.y1 = 176;
            self.flag1 = 1;
        }
        let l = self.dw(self.y1);
        Self::dospr(&mut self.spr3, l); // units of the timer: one line per frame
        if self.flag1 != 0 {
            // tens: scrolls for 16 frames after every wrap of the units
            self.y2 -= 1;
            if self.y2 == 16 {
                self.y2 = 176;
            }
            self.flag1 += 1;
            if self.flag1 == 17 {
                self.flag1 = 0;
            }
            let l = self.dw(self.y2);
            Self::dospr(&mut self.spr2, l);
        }
    }

    // ---------------------------------------------------------------- control (CCNInt: LetsGame ... NoMoveNut)
    /// AskJoy / AskMouse: (right, left, fire).
    fn joy(&mut self) -> (bool, bool, bool) {
        let d = self.dx_acc;
        self.dx_acc = 0.0;
        let fire = self.btn || self.clicked || self.key_j;
        self.clicked = false;
        (d > 0.0 || self.key_r, d < 0.0 || self.key_l, fire)
    }
    /// Fang: coconut gone (image 34 = blank), wait 50 frames.
    fn fang(&mut self) {
        self.n.y = 0;
        self.n.img = 34;
    }
    fn logic(&mut self) {
        let (right, left, fire) = self.joy();
        if self.wait_lock != 0 {
            // caught: everything stands still for 5 frames
            self.wait_lock -= 1;
            if self.wait_lock == 0 {
                self.fang();
            }
            return;
        }
        let h = &mut self.h;
        let mut move_herbie = true;
        if self.jump_lock {
            // jump: positions from HupfTab2 (x offset, y), image advances every 7th frame
            move_herbie = false;
            let d1 = self.a.tables.hupf[self.hupf_off];
            if d1 != -1 {
                let mut x = if h.img > 22 { d1 } else { 5 - d1 }; // left jump (images 20..22) mirrors the x offset
                x += self.x_off;
                if x >= 200 {
                    x = 210;
                }
                if x < 10 {
                    x = 5;
                }
                h.x = x;
                h.y = self.a.tables.hupf[self.hupf_off + 1] + 37;
                self.hupf_off += 2;
            }
            self.anim_counter += 1;
            if self.anim_counter == 7 {
                self.anim_counter = 0;
                h.img += 1;
                if h.img == 26 || h.img == 23 {
                    // EndJump / EndJump2
                    self.jump_lock = false;
                    self.hupf_off = 0;
                    move_herbie = true;
                    if h.img == 26 {
                        h.img = 19;
                        self.anim_counter = 3;
                    } else {
                        h.img = 0;
                    }
                }
            }
        }
        if move_herbie {
            let mut d1 = h.img;
            if right {
                if h.x <= 210 {
                    h.x += 2;
                }
                if d1 <= 9 {
                    h.x += 38; // turn from left to right: sprite offset
                    d1 = 10;
                } else {
                    self.anim_counter += 1;
                    if self.anim_counter == 4 {
                        self.anim_counter = 0;
                        d1 += 1;
                        if d1 == 20 {
                            d1 = 10;
                        }
                    }
                }
            }
            if left {
                if h.x >= 3 {
                    h.x -= 2;
                }
                self.anim_counter += 1;
                if self.anim_counter == 4 {
                    self.anim_counter = 0;
                    if d1 >= 10 {
                        h.x = (h.x - 38).max(0);
                    }
                    d1 += 1;
                    if d1 >= 10 {
                        d1 = 0;
                    }
                }
            }
            h.img = d1;
            if fire {
                // jump left (20..) or right (23..)
                self.x_off = h.x;
                h.img = if h.img >= 10 { 23 } else { 20 };
                self.jump_lock = true;
            }
        }
        // ---- coconut
        if self.n.img == 34 {
            self.wait_counter += 1;
            if self.wait_counter != 50 {
                return;
            }
            self.wait_counter = 0;
        }
        if self.n.y == 0 {
            self.n.x = self.rnd() + 20; // TakeNewX
            self.n.img = 33;
        }
        if !self.jump_lock {
            // catch: only while Herby is on the ground
            let y0 = self.h.y + 20;
            if (y0..=y0 + 10).contains(&self.n.y) {
                let x0 = self.h.x + 5 + if self.h.img >= 10 { 50 } else { 0 };
                if (x0..=x0 + 33).contains(&self.n.x) {
                    self.nut_counter += 1;
                    self.wait_lock = 5;
                    return; // (the SoundFX code is commented out in game.s)
                }
            }
        }
        self.n.y += 2 + [4, 10, 15].iter().filter(|&&k| self.nut_counter >= k).count() as i32;
        if self.n.y >= 256 {
            self.fang(); // missed
        }
    }

    // ---------------------------------------------------------------- drawing
    fn draw(&mut self) {
        let a = self.a.clone();
        let s = &mut self.scr;
        s.copy_from_slice(&a.bg.idx);
        bob(s, &a.herbie.idx, (112, 57), self.h.img, self.h.x, self.h.y);
        bob(s, &a.worm.idx, (80, 28), self.w.p.img - 26, self.w.p.x, self.w.p.y);
        bob(s, &a.nut.idx, (32, 16), self.n.img - 33, self.n.x, self.n.y);
        spr(s, &self.spr2, 11, 21); // sprites 2/3: colour 1 = register 21
        spr(s, &self.spr3, 23, 21);
        spr(s, &self.cnt2, 211, 25); // sprites 4/5: register 25
        spr(s, &self.cnt1, 223, 25);
        self.pal = self.colbuf.iter().map(|&c| (((c >> 8) & 15) * 17 * 65536 + ((c >> 4) & 15) * 17 * 256 + (c & 15) * 17) as u32).collect();
    }
    /// Snake animation + movement (the rest of DrawBobs2, after drawing).
    fn worm_step(&mut self) {
        let t = &self.a.tables;
        let w = &mut self.w;
        w.ac += 1;
        if w.ac == 8 {
            w.ac = 0;
            if t.anim[w.ai] == -1 {
                w.ai = 0;
            }
            w.p.img = t.anim[w.ai];
            w.ai += 1;
        }
        if w.rem == 0 {
            let c = t.mov[w.mi];
            if c == -1 {
                w.mi = 0;
                return;
            }
            w.rem = c;
            w.bits = t.mov[w.mi + 1];
            w.mi += 2;
        }
        w.rem -= 1;
        w.p.x += (w.bits & 1) - ((w.bits >> 1) & 1);
        w.p.y += ((w.bits >> 2) & 1) - ((w.bits >> 3) & 1);
    }
    /// Cycle: water colours 28..31.
    fn cycle(&mut self) {
        self.cyc_cnt += 1;
        if self.cyc_cnt == 5 {
            self.cyc_cnt = 0;
            self.colbuf[28..32].rotate_right(1);
        }
    }

    /// One 50 Hz frame (one CCNInt call).
    pub fn step(&mut self) {
        if self.done || self.paused {
            return;
        }
        if self.stop_cnt {
            self.end_wait += 1;
            self.done = self.end_wait >= END_WAIT;
            return;
        }
        self.do_the_sprite();
        self.timer += 1;
        self.stop_cnt = self.timer == TIMEOUT;
        self.logic();
        self.draw();
        self.worm_step();
        self.cycle();
    }

    /// Render into `out` (320x256, 0x00RRGGBB).
    pub fn render(&self, out: &mut [u32]) {
        for (o, &v) in out.iter_mut().zip(&self.scr) {
            *o = self.pal[(v & 31) as usize];
        }
        if self.paused {
            for (n, ch) in "GAME PAUSED".bytes().enumerate() {
                for r in 0..10 {
                    let b = self.font[(ch as usize - 32) * 10 + r];
                    for c in (0..8).filter(|c| (b >> (7 - c)) & 1 != 0) {
                        out[(60 + r) * W + 116 + n * 8 + c] = 0xffff00;
                    }
                }
            }
        }
    }
}
