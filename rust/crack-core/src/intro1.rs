//! Intro 1 (Linel logo, `intro1.S`): port of `tools/intro1_template.html`, function by function.
//! Screen: 356x284 lores (PAL overscan) plus a hires copyright line; `render` writes 712x284 (each lores pixel twice).
use crate::assets::{IdxImg, Intro1Assets};
use crate::topaz;
use std::sync::Arc;

pub const W: usize = 356; // visible frame, lores
pub const H: usize = 284;
pub const FB_W: usize = 2 * W; // render buffer is hires
const PX: usize = 154; // frame (0,0) = page pixel (154, -30)
const PY: i32 = 30;
const PAGE_W: usize = 512;
const PAGE_H: usize = 232; // bitmap 512 x 230 (+2 spare lines for the wrapped bobs)
const YPOS: i32 = 10;

const COLORMAP: [i32; 16] = [0x000, 0xEBA, 0xDA9, 0xC98, 0xB87, 0xA76, 0x965, 0x854, 0x754, 0x643, 0x532, 0x421, 0x321, 0x8c8, 0x6a6, 0x484];
const TAIL: [i32; 5] = [0xeef, 0xddf, 0xccf, 0xbbf, 0xfff];
const STLIST: [usize; 9] = [7, 6, 5, 4, 3, 2, 2, 1, 0]; // stern7..stern0 indexed by Str (1..8)
const GRAD: [u32; 8] = [0xddddee, 0xccccee, 0xaaaaee, 0x9999ee, 0x8888ee, 0x6666ee, 0x4444ee, 0x2222ee];
/// Copyright line: 0 = disk version (the HTML default), 1 = 1995 source.
pub const TEXTS: [&str; 2] = ["© 1988 by LINEL Switzerland", "© 1988-95 by René Straub"];

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Phase {
    Fade,
    Main,
    Presents,
    Delay,
    Wait,
    FadeOut,
    Done,
}

#[derive(Clone, Copy)]
enum Move {
    Pause(i32),
    To(i32, i32),
}

struct Bob {
    x: i32,
    y: i32,
    w: usize,
    h: usize,
    img: i32,
    anim_idx: usize,
    anim_cnt: i32,
    anim_speed: i32,
    anim: bool,
    moves: Vec<Move>,
    mv: usize,
    pause_cnt: i32,
}

#[derive(Clone, Copy)]
struct Star {
    x: i32,
    y: i32,
    str_: usize,
    scnt: i32,
    cur: usize,
}

pub struct Intro1 {
    a: Arc<Intro1Assets>,
    anim_seq: Vec<i32>,
    pal: [i32; 32],
    herby: Bob,
    logo: Bob,
    star: Option<Star>,
    phase: Phase,
    f: i32,
    cnt: i32,
    star_next: usize,
    pressed: bool,
    page: Vec<u8>,
    pub text: usize,
}

fn rgb(v: i32) -> u32 {
    (((v >> 8) & 15) as u32 * 17) << 16 | (((v >> 4) & 15) as u32 * 17) << 8 | (v & 15) as u32 * 17
}

fn new_bobs() -> (Bob, Bob) {
    let herby = Bob {
        x: 352,
        y: YPOS,
        w: 96,
        h: 72,
        img: 0,
        anim_idx: 0,
        anim_cnt: 0,
        anim_speed: 4,
        anim: true,
        moves: vec![Move::Pause(53), Move::To(547 - 16 + 32, YPOS)],
        mv: 0,
        pause_cnt: 0,
    };
    let logo = Bob {
        x: 352,
        y: YPOS,
        w: 176,
        h: 50,
        img: 16,
        anim_idx: 0,
        anim_cnt: 0,
        anim_speed: 4,
        anim: false,
        moves: vec![Move::To(632 - 16, YPOS)],
        mv: 0,
        pause_cnt: 0,
    };
    (herby, logo)
}

fn move_bob(b: &mut Bob) {
    // MoveBobs, speed 1, dx = dy = 1
    let Some(&m) = b.moves.get(b.mv) else { return };
    if let Move::Pause(p) = m {
        b.pause_cnt = p;
        b.mv += 1;
    }
    if b.pause_cnt > 0 {
        b.pause_cnt -= 1;
        return;
    }
    let Some(&Move::To(tx, ty)) = b.moves.get(b.mv) else { return };
    if b.x == tx && b.y == ty {
        b.mv += 1;
        return;
    }
    b.x += (tx - b.x).signum();
    b.y += (ty - b.y).signum();
    if b.x == tx && b.y == ty {
        b.mv += 1;
    }
}

fn anim_bob(b: &mut Bob, seq: &[i32]) {
    if !b.anim {
        return;
    }
    b.anim_cnt += 1;
    if b.anim_cnt != b.anim_speed {
        return;
    }
    b.anim_cnt = 0;
    loop {
        let Some(&v) = seq.get(b.anim_idx) else { return };
        if v == -3 {
            return;
        }
        if v == -1 {
            b.anim_idx = 0;
            continue;
        }
        b.img = v;
        b.anim_idx += 1;
        return;
    }
}

/// Draw into the 512-wide page buffer. The Amiga bitplane pointer sits 20 bytes (160 px) into the 64-byte line,
/// so x >= 352 runs off the end of a line and wraps to the left edge of the next line.
fn draw_bob(buf: &mut [u8], b: &Bob, sheet: &IdxImg, herby: bool) {
    let sx = if herby { b.img as usize * 96 } else { 0 };
    let base = b.y as i64 * PAGE_W as i64 + 160 + b.x as i64;
    for r in 0..b.h {
        for c in 0..b.w {
            let si = r * sheet.w + sx + c;
            if !sheet.mask[si] {
                continue;
            }
            let di = base + (r * PAGE_W + c) as i64;
            if di >= 0 && (di as usize) < buf.len() {
                buf[di as usize] = sheet.idx[si];
            }
        }
    }
}

impl Intro1 {
    pub fn new(a: Arc<Intro1Assets>) -> Intro1 {
        let mut anim_seq = Vec::new();
        for _ in 0..5 {
            anim_seq.extend(0..=12);
        }
        anim_seq.extend([0, 13, 13, 14, 14, 15, 15, 14, 14, 13, 13, 1, -3]);
        let mut page = vec![0u8; PAGE_W * PAGE_H];
        for y in 0..230 {
            page[y * PAGE_W..y * PAGE_W + 512].copy_from_slice(&a.page.idx[y * a.page.w..y * a.page.w + 512]);
        }
        let (herby, logo) = new_bobs();
        let mut s = Intro1 {
            a,
            anim_seq,
            pal: [0x222; 32],
            herby,
            logo,
            star: None,
            phase: Phase::Fade,
            f: 0,
            cnt: 0,
            star_next: 0,
            pressed: false,
            page,
            text: 0,
        };
        s.reset();
        s
    }

    fn reset_palette(&mut self) {
        self.pal[..16].copy_from_slice(&COLORMAP);
        for i in 16..24 {
            self.pal[i] = 0x222;
        }
        for i in 24..27 {
            self.pal[i] = 0x000; // 'PRESENTS' invisible until FadeInLogo (as in the screenshots)
        }
        self.pal[27..32].copy_from_slice(&TAIL);
    }

    pub fn reset(&mut self) {
        self.reset_palette();
        (self.herby, self.logo) = new_bobs();
        self.phase = Phase::Fade;
        self.f = 0;
        self.cnt = 0;
        self.star_next = 0;
        self.star = None;
    }

    pub fn phase(&self) -> Phase {
        self.phase
    }
    pub fn done(&self) -> bool {
        self.phase == Phase::Done
    }
    /// Mouse button state (standalone page behaviour: ends the main loop / the wait).
    pub fn button(&mut self, down: bool) {
        self.pressed = down;
    }
    /// Flow behaviour of the HTML page (click, Esc, Space, Enter): end the intro at once.
    pub fn skip(&mut self) {
        self.phase = Phase::Done;
    }

    fn step_colors(&mut self) {
        // FadeOut: every colour 1..31 moves 1 step per channel towards $222
        for i in 1..32 {
            let v = self.pal[i];
            let mut out = 0;
            for sh in [8, 4, 0] {
                let mut a = (v >> sh) & 15;
                if a < 2 {
                    a += 1;
                } else if a > 2 {
                    a -= 1;
                }
                out |= a << sh;
            }
            self.pal[i] = out;
        }
    }

    /// One 50 Hz frame.
    pub fn step(&mut self) {
        let d = &self.a.tables;
        match self.phase {
            Phase::Fade => {
                // 15 x (WaitTOF, WaitTOF, copy 8 colours)
                self.f += 1;
                if self.f % 2 == 0 {
                    if let Some(row) = d.o1.get((self.f / 2 - 1) as usize) {
                        for i in 0..8 {
                            self.pal[16 + i] = row[i];
                        }
                    }
                }
                if self.f >= 30 {
                    self.phase = Phase::Main;
                    self.cnt = 0;
                }
            }
            Phase::Main => {
                // VBlankInt
                self.cnt += 1;
                if self.star_next < d.stars.len() && d.stars[self.star_next][0] <= self.cnt {
                    let s = d.stars[self.star_next];
                    self.star = Some(Star { x: s[1], y: s[2], str_: 1, scnt: 0, cur: 0 });
                    self.star_next += 1;
                }
                if let Some(st) = &mut self.star {
                    if st.str_ != 0 {
                        st.cur = st.str_;
                        st.scnt += 1;
                        if st.scnt == 2 {
                            st.scnt = 0;
                            st.str_ += 1;
                            if st.str_ == 9 {
                                st.str_ = 0;
                                st.cur = 0;
                            }
                        }
                    }
                }
                if self.cnt >= 332 || self.pressed {
                    self.phase = Phase::Presents;
                    self.f = 0;
                    return;
                }
                anim_bob(&mut self.herby, &self.anim_seq);
                move_bob(&mut self.herby);
                move_bob(&mut self.logo);
            }
            Phase::Presents => {
                // FadeInLogo: 10 steps
                if let Some(row) = d.c5.get(self.f as usize) {
                    self.pal[24] = row[0];
                    self.pal[25] = row[1];
                    self.pal[26] = row[2];
                }
                self.f += 1;
                if self.f >= 10 {
                    self.phase = Phase::Delay;
                    self.f = 0;
                }
            }
            Phase::Delay => {
                // ShortDelay = 100 ticks
                self.f += 1;
                if self.f >= 100 {
                    self.phase = Phase::Wait;
                    self.f = 0;
                }
            }
            Phase::Wait => {
                // Timer 250 or mouse button
                self.f += 1;
                if self.f >= 250 || self.pressed {
                    self.phase = Phase::FadeOut;
                    self.f = 0;
                }
            }
            Phase::FadeOut => {
                self.step_colors();
                self.f += 1;
                if self.f >= 26 {
                    self.phase = Phase::Done;
                }
            }
            Phase::Done => {}
        }
    }

    fn draw_star(&self, out: &mut [u32]) {
        let Some(st) = self.star else { return };
        if st.cur == 0 {
            return;
        }
        let pat = &self.a.tables.stern[STLIST[st.cur]];
        let (left, top) = (2 * st.x - 107, st.y - 26);
        let col = rgb(self.pal[19]); // both bitplanes set => colour 3 => sprite palette entry 19
        for r in 0..25 {
            let w = pat[r];
            if w == 0 {
                continue;
            }
            for i in 0..16 {
                if (w >> (15 - i)) & 1 == 0 {
                    continue;
                }
                let (fx, fy) = (left + i, top + r as i32);
                if fx < 0 || fx >= W as i32 || fy < 0 || fy >= H as i32 {
                    continue;
                }
                let o = fy as usize * FB_W + 2 * fx as usize;
                out[o] = col;
                out[o + 1] = col;
            }
        }
    }

    /// Render into `out` (712x284, 0x00RRGGBB).
    pub fn render(&self, out: &mut [u32]) {
        let mut buf = self.page.clone();
        // Bobs are drawn in the main phase and stay on screen afterwards (final frame is frozen).
        if self.phase != Phase::Fade {
            draw_bob(&mut buf, &self.herby, &self.a.herby, true);
            draw_bob(&mut buf, &self.logo, &self.a.logo, false);
        }
        let rgbs: Vec<u32> = self.pal.iter().map(|&v| rgb(v)).collect();
        for fy in 0..H {
            let py = fy as i32 - PY;
            for fx in 0..W {
                let idx = if py < 0 || py >= PAGE_H as i32 { 0 } else { buf[py as usize * PAGE_W + fx + PX] };
                let c = rgbs[idx as usize & 31];
                out[fy * FB_W + 2 * fx] = c;
                out[fy * FB_W + 2 * fx + 1] = c;
            }
        }
        if matches!(self.phase, Phase::Main | Phase::Presents) {
            self.draw_star(out);
        }
        // hires copyright line (copper changes colour 1 each line): x 465, line 242
        topaz::draw(out, FB_W, 465, 242, TEXTS[self.text.min(1)], &GRAD);
    }
}
